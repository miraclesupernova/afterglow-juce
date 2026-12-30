// ActivationComponent's fields: the serial and the trial's email, what they take and what they say
// of a paste that is too long. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// The longest serial the server takes, an earlier system's own keys among them.
constexpr int kMaxSerial = 128;
/// The longest email address there is.
constexpr int kMaxTrialEmail = 254;

/// Set on a field while its text is a cut one.
const juce::Identifier kCut{"afterglow.cut"};

int limitOf(const juce::TextEditor& field, const juce::TextEditor& serial) {
    return &field == &serial ? kMaxSerial : kMaxTrialEmail;
}

/// Keeps a field to its limit, whatever is pasted: a megabyte of text would hold the host's
/// message thread for minutes. It marks the field when it cut something, for the screen to say so.
class FieldLimit final : public juce::TextEditor::LengthAndCharacterRestriction {
  public:
    explicit FieldLimit(int most) : LengthAndCharacterRestriction(most, {}) {}
    juce::String filterNewText(juce::TextEditor& field, const juce::String& typed) override {
        const juce::String kept = LengthAndCharacterRestriction::filterNewText(field, typed);
        field.getProperties().set(kCut, kept.length() < typed.length());
        return kept;
    }
};

} // namespace

void ActivationComponent::setUpFields() {
    serial_.onReturnKey = [this] { activate_.triggerClick(); };
    // The field takes Esc for itself: back from another serial all the same.
    serial_.onEscapeKey = [this] { goBack(); };
    serial_.onTextChange = [this] { serialChanged(); };
    email_.onReturnKey = [this] { trial_.triggerClick(); };
    email_.onTextChange = [this] { refresh(); }; // the news box counts with an address
    for (auto* e : {&serial_, &email_}) {
        e->setInputFilter(new FieldLimit(limitOf(*e, serial_)), true);
        addChildComponent(*e);
    }
}

/// A serial pasted in any shape (spaces, lower case, no dashes) becomes the printed one, once
/// it is whole.
void ActivationComponent::serialChanged() {
    const std::string typed = serial_.getText().trim().toStdString();
    if (const auto parsed = parseSerial(typed);
        parsed.ok() && parsed.format == SerialFormat::Afterglow && parsed.canonical != typed) {
        serial_.setText(juce::String(parsed.canonical), false);
        serial_.moveCaretToEnd();
    }
    serialEdited_ = true;
    refresh();
    if (isCut(serial_)) { // the hint's place says it, and a screen reader doesn't watch that
        juce::AccessibilityHandler::postAnnouncement(
            cutWords(serial_), juce::AccessibilityHandler::AnnouncementPriority::medium);
    }
}

bool ActivationComponent::isCut(const juce::TextEditor& field) const {
    // Not once some of it was taken out again.
    return static_cast<bool>(field.getProperties()[kCut]) &&
           field.getTotalNumChars() >= limitOf(field, serial_);
}

juce::String ActivationComponent::cutWords(const juce::TextEditor& field) const {
    return text()(Msg::HintCut, {{"count", juce::String(limitOf(field, serial_))}});
}

} // namespace afterglow::juce_adapter
