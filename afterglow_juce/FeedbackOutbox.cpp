// FeedbackOutbox: a user's message to the seller, sent on a thread of its own. Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

// JUCE's curl can't be woken from a wait on Linux, which lasts up to the connection timeout: so
// long can deleting the outbox take there. Elsewhere cancel() ends it at once.
#if JUCE_LINUX || JUCE_BSD
constexpr int kLongestConnectMs = 3'000;
#else
constexpr int kLongestConnectMs = std::numeric_limits<int>::max();
#endif

class PluginFeedbackLine final : public FeedbackLine {
  public:
    explicit PluginFeedbackLine(const PluginConfig& config) : transport_(config.apiBase) {
        const TransportTimeouts t = transportTimeouts(config);
        transport_.setTimeoutMs(std::min(t.connectMs, kLongestConnectMs));
        transport_.setDeadlineMs(t.deadlineMs);
    }
    HttpResponse send(const HttpRequest& request) override { return transport_.send(request); }
    void cancel() override { transport_.cancel(); }

  private:
    JuceTransport transport_;
};

/// The draft as it is sent.
FeedbackOutbox::Draft cleaned(const FeedbackOutbox::Draft& draft) {
    const auto clean = [](const juce::String& s) {
        return juce::String::fromUTF8(cleanFeedbackText(s.toStdString()).c_str());
    };
    return {draft.kind, clean(draft.message), clean(draft.email)};
}

/// What ask gives, or a default: a plugin's own function may be missing or throw.
template <typename Ask> auto askOr(const Ask& ask) noexcept -> decltype(ask()) {
    try {
        return ask ? ask() : decltype(ask()){};
    } catch (...) {
        return {};
    }
}

FeedbackOutbox::Problem problemOf(FeedbackAnswer::Kind kind) {
    using Answer = FeedbackAnswer::Kind;
    using Problem = FeedbackOutbox::Problem;
    switch (kind) {
    case Answer::Received:
        return Problem::None;
    case Answer::NoAnswer:
    case Answer::IdReused: // a second new ID refused: nothing a user can change
        return Problem::Unreachable;
    case Answer::Limited:
        return Problem::TooMany;
    case Answer::Unavailable:
        return Problem::Unavailable;
    case Answer::BadEmail:
        return Problem::BadEmail;
    case Answer::BadMessage:
        return Problem::BadMessage;
    }
    return Problem::Unavailable;
}

/// A random ID. JUCE's own where the system gives no random bytes.
std::string freshSubmissionId() {
    platform::SystemEntropy entropy;
    if (auto id = newSubmissionId(entropy)) {
        return *id;
    }
    return juce::Uuid().toDashedString().toStdString();
}

} // namespace

FeedbackPorts FeedbackOutbox::pluginPorts() {
    FeedbackPorts p;
    p.config = [] { return pluginConfig(); };
    p.connect = [](const PluginConfig& c) { return std::make_unique<PluginFeedbackLine>(c); };
    p.from = [] { return thisBuild(); };
    p.holderEmail = [] {
        // The controller every PluginSession of this binary shares. Without one this makes it,
        // unstarted, and it goes again: no licence, so no address.
        const juce::SharedResourcePointer<LicenseController> controller;
        const auto holder = controller->licensedTo();
        return holder ? holder->email : juce::String();
    };
    return p;
}

FeedbackOutbox::FeedbackOutbox() : FeedbackOutbox(pluginPorts()) {}

FeedbackOutbox::FeedbackOutbox(FeedbackPorts ports) : ports_(std::move(ports)) {}

FeedbackOutbox::~FeedbackOutbox() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        cancelled_ = true;
    }
    wake_.notify_all();
    if (line_ != nullptr) {
        line_->cancel();
    }
    joinThread();
    cancelPendingUpdate();
}

void FeedbackOutbox::joinThread() {
    if (thread_.joinable()) {
        thread_.join();
    }
}

void FeedbackOutbox::setDraft(const Draft& draft) {
    if (state_ == State::Sending || draft == draft_) {
        return;
    }
    emailOffered_ = emailOffered_ || draft.email != draft_.email; // theirs from now on
    draft_ = draft;
    problem_ = Problem::None;
    changed();
}

void FeedbackOutbox::offerEmail(const juce::String& email) {
    if (emailOffered_ || state_ == State::Sending || !looksLikeEmail(email.toStdString())) {
        return;
    }
    emailOffered_ = true;
    draft_.email = email;
    changed();
}

void FeedbackOutbox::offerHolderEmail() {
    if (!emailOffered_) {
        offerEmail(askOr(ports_.holderEmail));
    }
}

int FeedbackOutbox::messageLength() const {
    return static_cast<int>(characterCount(cleanFeedbackText(draft_.message.toStdString())));
}

bool FeedbackOutbox::canSend() const {
    const int length = state_ == State::Sending ? 0 : messageLength();
    return length > 0 && length <= kMaxMessage;
}

const DeviceDetails& FeedbackOutbox::from() {
    if (!from_) {
        from_ = askOr(ports_.from);
        from_->name.clear();
    }
    return *from_;
}

juce::String FeedbackOutbox::supportEmail() const {
    const juce::String email = askOr(ports_.config).supportEmail.trim();
    return looksLikeEmail(email.toStdString()) ? email : juce::String();
}

void FeedbackOutbox::fail(Problem problem) {
    state_ = State::Writing;
    problem_ = problem;
    changed();
}

void FeedbackOutbox::send() {
    if (!canSend()) {
        return;
    }
    const Draft draft = cleaned(draft_);
    if (draft.email.isNotEmpty() && !looksLikeEmail(draft.email.toStdString())) {
        fail(Problem::BadEmail);
        return;
    }
    if (!tried_ || *tried_ != draft) { // other content is another message
        tried_ = draft;
        submissionId_ = freshSubmissionId();
    }
    joinThread(); // the last send's, which has answered
    retrying_ = false;
    try {
        const PluginConfig config = ports_.config();
        line_ = ports_.connect(config);
        if (line_ == nullptr) {
            fail(Problem::Unavailable);
            return;
        }
        Feedback feedback{submissionId_, draft.kind, draft.message.toStdString(),
                          draft.email.toStdString(), from()};
        thread_ = std::thread([this, api = config.api, f = std::move(feedback)] { run(api, f); });
    } catch (const std::system_error&) { // no thread to be had now
        fail(Problem::Unreachable);
        return;
    } catch (...) {
        fail(Problem::Unavailable);
        return;
    }
    state_ = State::Sending;
    problem_ = Problem::None;
    changed();
}

bool FeedbackOutbox::pause(int ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    return !wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return cancelled_; });
}

void FeedbackOutbox::run(const ApiConfig& api, Feedback feedback) noexcept {
    Result result;
    try {
        result = tryAll(api, feedback);
    } catch (...) { // out of memory, or a Transport that throws: as if no answer came
        result = {};
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (cancelled_) {
            return;
        }
        result_ = std::move(result);
    }
    triggerAsyncUpdate();
}

FeedbackOutbox::Result FeedbackOutbox::tryAll(const ApiConfig& api, Feedback& feedback) {
    platform::SystemEntropy entropy;
    bool renewed = false;
    for (std::size_t tries = 0;;) {
        const FeedbackAnswer answer = sendFeedback(*line_, entropy, api, feedback);
        if (answer.kind == FeedbackAnswer::Kind::IdReused && !renewed) {
            renewed = true;
            feedback.submissionId = freshSubmissionId();
            continue;
        }
        if (answer.kind != FeedbackAnswer::Kind::NoAnswer || tries >= ports_.retryWaitsMs.size()) {
            return {answer, feedback.submissionId};
        }
        retrying_ = true;
        triggerAsyncUpdate();
        if (!pause(ports_.retryWaitsMs[tries++])) {
            return {answer, feedback.submissionId};
        }
    }
}

void FeedbackOutbox::handleAsyncUpdate() {
    std::optional<Result> result;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        result.swap(result_);
    }
    if (result) {
        if (!result->submissionId.empty()) {
            submissionId_ = result->submissionId;
        }
        problem_ = problemOf(result->answer.kind);
        state_ = problem_ == Problem::None ? State::Sent : State::Writing;
        if (state_ == State::Sent) {
            sent_ = *tried_;
            tried_.reset();
            draft_.message.clear();
        }
    }
    changed();
}

void FeedbackOutbox::startOver() {
    if (state_ == State::Sent) {
        state_ = State::Writing;
        changed();
    }
}

void FeedbackOutbox::finishNow() {
    joinThread();
    handleUpdateNowIfNeeded();
}

} // namespace afterglow::juce_adapter
