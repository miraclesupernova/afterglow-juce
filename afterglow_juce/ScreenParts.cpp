// ScreenLabel. The segmented control is in SegmentedControl.cpp, the confirm sheet in
// ConfirmSheet.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

namespace {

/// The neutral skin, for a part outside any window; deleted with JUCE's other singletons.
class NeutralSkin : public juce::DeletedAtShutdown {
  public:
    ~NeutralSkin() override { clearSingletonInstance(); }
    SkinLookAndFeel skin;
    JUCE_DECLARE_SINGLETON(NeutralSkin, false)
};
JUCE_IMPLEMENT_SINGLETON(NeutralSkin)

juce::Font roleFont(const juce::Component& c, TextRole role) {
    return skinOf(c).font(role);
}

} // namespace

const SkinLookAndFeel& skinOf(const juce::Component& c) {
    for (const auto* p = &c; p != nullptr; p = p->getParentComponent()) {
        if (const auto* holder = dynamic_cast<const ActivationComponent*>(p)) {
            return holder->skin();
        }
        if (const auto* form = dynamic_cast<const FeedbackComponent*>(p)) {
            return form->skin();
        }
    }
    if (const auto* own = dynamic_cast<const SkinLookAndFeel*>(&c.getLookAndFeel())) {
        return *own;
    }
    return NeutralSkin::getInstance()->skin;
}

const Theme& themeOf(const juce::Component& c) {
    return skinOf(c).theme();
}

ScreenLabel::ScreenLabel(TextRole role, bool oneLine) : role_(role), oneLine_(oneLine) {
    setMinimumHorizontalScale(1.0F);
    setBorderSize({});
}

void ScreenLabel::setRole(TextRole role) {
    for (auto& s : spans_) { // the words in the label's own role go with it
        s.role = s.role == role_ ? role : s.role;
    }
    role_ = role;
    repaint();
}

void ScreenLabel::setSpans(std::vector<Span> spans) {
    juce::String all;
    for (const auto& s : spans) {
        all += s.text;
    }
    spans_ = std::move(spans);
    setText(all, juce::dontSendNotification);
    repaint();
}

void ScreenLabel::setWords(const juce::String& words) {
    setSpans({{words, role_}});
}

void ScreenLabel::setCentred(bool centred) {
    centred_ = centred;
    repaint();
}

void ScreenLabel::setLinePitch(int pitch) {
    pitch_ = pitch;
    repaint();
}

juce::AttributedString ScreenLabel::layoutText(float width) const {
    juce::AttributedString a;
    a.setWordWrap(oneLine_ ? juce::AttributedString::none : juce::AttributedString::byWord);
    a.setJustification(centred_ ? juce::Justification::centredTop : juce::Justification::topLeft);
    const juce::Colour colour = findColour(juce::Label::textColourId);
    const juce::Font base = roleFont(*this, role_);
    const int pitch = pitch_ > 0 ? pitch_ : skinOf(*this).linePitch(role_);
    a.setLineSpacing(std::max(0.0F, static_cast<float>(pitch) - base.getHeight()));
    // Named, not a temporary in the conditional: that copied spans_ and GCC warned of a
    // dangling reference.
    std::vector<Span> words;
    if (spans_.empty()) {
        words.push_back({getText(), role_});
    }
    const auto& spans = spans_.empty() ? words : spans_;
    for (const auto& s : spans) {
        juce::Font f = s.role == role_ ? base : roleFont(*this, s.role);
        if (s.role == TextRole::Mono) { // a code in words: the words' size
            f = compat::sized(f, base.getHeight() * compat::emOfHeight(base) - 1.0F);
        }
        a.append(s.text, f, colour);
    }
    juce::ignoreUnused(width);
    return a;
}

int ScreenLabel::heightFor(int width) const {
    const int pitch = pitch_ > 0 ? pitch_ : skinOf(*this).linePitch(role_);
    if (getText().isEmpty()) {
        return 0;
    }
    if (oneLine_) {
        return pitch;
    }
    juce::TextLayout layout;
    layout.createLayout(layoutText(static_cast<float>(width)), static_cast<float>(width));
    return std::max(1, layout.getNumLines()) * pitch;
}

std::vector<int> ScreenLabel::paragraphTops(int width) const {
    const int pitch = pitch_ > 0 ? pitch_ : skinOf(*this).linePitch(role_);
    const juce::String words = getText();
    std::vector<int> tops;
    if (words.isEmpty()) {
        return tops;
    }
    juce::TextLayout layout;
    layout.createLayout(layoutText(static_cast<float>(width)), static_cast<float>(width));
    int line = 0;
    for (int start = 0; start >= 0;) {
        // The first line that reaches into the paragraph: a wrapped one before it ends sooner.
        while (line + 1 < layout.getNumLines() &&
               layout.getLine(line).stringRange.getEnd() <= start) {
            ++line;
        }
        tops.push_back(line * pitch);
        const int newline = words.indexOfChar(start, '\n');
        start = newline < 0 ? -1 : newline + 1;
    }
    return tops;
}

int ScreenLabel::naturalWidth() const {
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths(layoutText(100'000.0F), 100'000.0F);
    float widest = 0;
    for (int i = 0; i < layout.getNumLines(); ++i) {
        widest = std::max(widest, layout.getLine(i).getLineBoundsX().getLength());
    }
    return juce::roundToInt(std::ceil(widest));
}

void ScreenLabel::setSpokenTitle(const juce::String& spoken) {
    if (spoken == spoken_) {
        return;
    }
    spoken_ = spoken;
    if (auto* h = getAccessibilityHandler()) {
        h->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
    }
}

std::unique_ptr<juce::AccessibilityHandler> ScreenLabel::createAccessibilityHandler() {
    // As juce::Label's, read-only, but reading the spoken title where there is one.
    struct Handler : juce::AccessibilityHandler {
        struct Value : juce::AccessibilityTextValueInterface {
            explicit Value(ScreenLabel& l) : label(l) {}
            bool isReadOnly() const override { return true; }
            juce::String getCurrentValueAsString() const override { return label.spokenText(); }
            void setValueAsString(const juce::String&) override {}
            ScreenLabel& label;
        };
        explicit Handler(ScreenLabel& l)
            : AccessibilityHandler(l, juce::AccessibilityRole::label, {},
                                   {std::make_unique<Value>(l)}),
              label(l) {}
        juce::String getTitle() const override { return label.spokenText(); }
        juce::String getHelp() const override { return label.getTooltip(); }
        ScreenLabel& label;
    };
    return std::make_unique<Handler>(*this);
}

void ScreenLabel::paint(juce::Graphics& g) {
    if (getText().isEmpty()) {
        return;
    }
    const auto area = getLocalBounds().toFloat();
    const int pitch = pitch_ > 0 ? pitch_ : skinOf(*this).linePitch(role_);
    if (oneLine_) { // the headline: one line, ellipsised, never wrapped
        const juce::Font f = roleFont(*this, role_);
        g.setFont(f);
        g.setColour(findColour(juce::Label::textColourId));
        g.drawText(getText(), area.withHeight(static_cast<float>(pitch)),
                   centred_ ? juce::Justification::centred : juce::Justification::centredLeft,
                   true);
        return;
    }
    juce::TextLayout layout;
    layout.createLayout(layoutText(area.getWidth()), area.getWidth());
    // Each line centred in its pitch, as CSS's line-height does.
    const juce::Font base = roleFont(*this, role_);
    const float half = (static_cast<float>(pitch) - base.getHeight()) / 2.0F;
    layout.draw(g, area.translated(0.0F, half));
}

void HintedEditor::setHint(const juce::String& hint) {
    if (hint != hint_) {
        hint_ = hint;
        setDescription(hint); // for a screen reader, which can't see it drawn
        repaint();
    }
}

void HintedEditor::paintOverChildren(juce::Graphics& g) {
    juce::TextEditor::paintOverChildren(g);
    if (hint_.isEmpty() || !isEmpty()) {
        return;
    }
    const auto area = getLocalBounds().withTrimmedLeft(getLeftIndent());
    const juce::Font font = getFont();
    g.setColour(themeOf(*this).placeholder);
    if (!isMultiLine()) {
        g.setFont(font);
        g.drawText(hint_, area, juce::Justification::centredLeft, true);
        return;
    }
    juce::AttributedString words;
    words.setWordWrap(juce::AttributedString::byWord);
    words.setLineSpacing(getLineSpacing() * font.getHeight() - font.getHeight());
    words.append(hint_, font, themeOf(*this).placeholder);
    words.draw(g, area.withTrimmedRight(getLeftIndent()).withTrimmedTop(getTopIndent()).toFloat());
}

} // namespace afterglow::juce_adapter::detail
