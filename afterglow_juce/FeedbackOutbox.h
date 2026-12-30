/// @file FeedbackOutbox.h
/// Feedback without a UI: one user's message to the seller, a bug or an idea, its draft and its
/// sending. FeedbackComponent is a form over it; a plugin with a form of its own needs only this.
///
/// - Own it where the plugin's state lives (the AudioProcessor, or the app), never in the
///   editor: closing a window then neither loses what was typed nor stops a message on its way.
/// - Making one does nothing: no pluginConfig() call, file, thread or network. Those wait for
///   send(), so a host's scan is unaffected.
/// - A message has an ID it keeps on every try, so the seller gets it once however often it is
///   sent; other content gets another. No answer or a server error is tried again by itself
///   after a pause (FeedbackPorts::retryWaitsMs). Any other answer is final: a Problem to put
///   into words.
/// - The draft is kept until the server has the message, in memory only: it lasts as long as
///   the plugin is loaded.
/// - Several forms may show one outbox, and every instance of a plugin has its own.
///
/// Message thread only, but for the destructor: a host may destroy its plugin on any thread. It
/// broadcasts a change, before the call that made it returns, when the
/// draft, the state, the problem or retrying() changes. The request runs on a thread of the
/// outbox's own; the destructor cancels it and waits for the thread, not for the network (on
/// Linux within about a second).
#pragma once

#include "JuceTransport.h"
#include "MessageLink.h"
#include "PluginConfig.h"

#include <afterglow/device_details.hpp>
#include <afterglow/feedback.hpp>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace afterglow::juce_adapter {

/// The way to the server: a Transport whose request can be ended.
class FeedbackLine : public Transport {
  public:
    /// Ends the request in flight, and answers any later one at once with status 0. Any thread.
    virtual void cancel() = 0;
};

/// What an outbox needs of the plugin around it. FeedbackOutbox::pluginPorts() are a build's
/// own; change one for a plugin that knows better, or all of them for a test that plays the
/// server. An exception from any of them counts as no answer from it.
struct FeedbackPorts {
    /// The seller's configuration, asked for at each send.
    std::function<PluginConfig()> config;
    /// A new way to the server, at each send.
    std::function<std::unique_ptr<FeedbackLine>(const PluginConfig&)> connect;
    /// What goes with the message: the plugin's version and format, the host and the OS. Asked
    /// for once, by the first form shown or the first send. The computer's name is never sent.
    std::function<DeviceDetails()> from;
    /// The address offerHolderEmail() offers; empty when none is known.
    std::function<juce::String()> holderEmail;
    /// The pauses, in milliseconds, before each further try when no answer came.
    std::vector<int> retryWaitsMs{1'500, 4'000};
};

/// The draft and the sending of one user's feedback.
class FeedbackOutbox final : public juce::ChangeBroadcaster {
  public:
    using Kind = FeedbackKind;

    /// What the user wrote, as typed.
    struct Draft {
        Kind kind = Kind::Bug;
        juce::String message;
        juce::String email; ///< Where to answer; empty for none.
        bool operator==(const Draft& other) const {
            return kind == other.kind && message == other.message && email == other.email;
        }
        bool operator!=(const Draft& other) const { return !(*this == other); }
    };

    enum class State {
        Writing, ///< A draft, perhaps with a Problem from the last try.
        Sending,
        Sent, ///< The server has it: the message is cleared, the kind and the address stay.
    };

    /// Why the last send didn't work. The draft is still there.
    enum class Problem {
        NoProblem,
        Unreachable, ///< No answer, after every try: sending again may work.
        TooMany,     ///< The server's limit for this network or this seller: later may work.
        Unavailable, ///< The seller takes no feedback here: offer supportEmail().
        BadEmail,    ///< The address isn't one.
        BadMessage,  ///< The server can't take the text.
    };

    /// The most characters (code points) a message may have once cleaned.
    static constexpr int kMaxMessage = static_cast<int>(kMaxFeedbackMessage);
    static constexpr int kMaxEmail = static_cast<int>(kMaxFeedbackEmail);

    /// This build's outbox (pluginPorts()).
    FeedbackOutbox();
    explicit FeedbackOutbox(FeedbackPorts ports);
    ~FeedbackOutbox() override;
    FeedbackOutbox(const FeedbackOutbox&) = delete;
    FeedbackOutbox& operator=(const FeedbackOutbox&) = delete;

    /// pluginConfig(), a JuceTransport with its timeouts, thisBuild(), and the email of whom
    /// the licence in use is for.
    static FeedbackPorts pluginPorts();

    const Draft& draft() const noexcept { return draft_; }
    /// Replaces the draft. A change takes the last Problem away. Ignored while Sending.
    void setDraft(const Draft& draft);
    /// Fills the address in, the first time only and never over the user's own: one they
    /// cleared stays cleared. Ignored when it isn't an address.
    void offerEmail(const juce::String& email);
    /// Offers the address FeedbackPorts::holderEmail knows.
    void offerHolderEmail();

    /// Whether there is a message to send, no longer than kMaxMessage, and none on its way.
    bool canSend() const;
    /// The characters the message would be sent with, to compare with kMaxMessage.
    int messageLength() const;
    /// Sends the draft. Nothing when it can't (canSend()).
    void send();
    /// After Sent: back to Writing, for another.
    void startOver();

    State state() const noexcept { return state_; }
    Problem problem() const noexcept { return problem_; }
    /// Sending, and the first try got no answer.
    bool retrying() const noexcept { return state_ == State::Sending && retrying_.load(); }
    /// The last message the server took, as it was sent.
    const Draft& sent() const noexcept { return sent_; }
    /// What goes with the message, for the form to show. Its name is always empty.
    const DeviceDetails& from();
    /// PluginConfig::supportEmail; empty when the build gave none, or not an address.
    juce::String supportEmail() const;

    /// Waits for the send in flight, pauses included, and delivers its answer now: for a test
    /// without a message loop.
    void finishNow();

  private:
    struct Result {
        FeedbackAnswer answer;
        std::string submissionId; ///< The one it was last sent under.
    };

    void run(const ApiConfig& api, Feedback feedback) noexcept; ///< The thread.
    Result tryAll(const ApiConfig& api, Feedback& feedback);
    void fail(Problem problem);
    /// Waits ms; false when cancelled first.
    bool pause(int ms);
    void joinThread();
    /// Has the message thread deliver() soon. The thread.
    void tell();
    /// Takes the thread's result, if there is one, and says what changed. Message thread.
    void deliver();
    void changed() { sendSynchronousChangeMessage(); }

    const std::shared_ptr<detail::MessageLink<FeedbackOutbox>> link_;
    FeedbackPorts ports_;
    std::optional<DeviceDetails> from_;
    Draft draft_;
    Draft sent_;
    bool emailOffered_ = false;
    State state_ = State::Writing;
    Problem problem_ = Problem::NoProblem;
    std::optional<Draft> tried_; ///< What submissionId_ was made for.
    std::string submissionId_;

    std::unique_ptr<FeedbackLine> line_; ///< Outlives the thread that uses it.
    std::thread thread_;
    std::atomic<bool> retrying_{false};
    std::atomic<bool> news_{false}; ///< deliver() has something to say.
    std::mutex mutex_;
    std::condition_variable wake_;
    bool cancelled_ = false;       // guarded by mutex_
    std::optional<Result> result_; // guarded by mutex_

    JUCE_LEAK_DETECTOR(FeedbackOutbox)
};

} // namespace afterglow::juce_adapter
