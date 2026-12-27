// SegmentedControl: the licence window's tabs. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {

/// A segment, for a screen reader: a radio button that picks itself.
class SegmentedControl::Segment : public juce::Component {
  public:
    Segment(SegmentedControl& owner, int index) : owner_(owner), index_(index) {
        setInterceptsMouseClicks(false, false);
        setWantsKeyboardFocus(false);
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
        struct Handler : juce::AccessibilityHandler {
            explicit Handler(Segment& s)
                : AccessibilityHandler(s, juce::AccessibilityRole::radioButton,
                                       juce::AccessibilityActions().addAction(
                                           juce::AccessibilityActionType::press,
                                           [&s] { s.owner_.select(s.index_, true); })),
                  segment(s) {}
            juce::AccessibleState getCurrentState() const override {
                auto state = AccessibilityHandler::getCurrentState().withCheckable();
                return segment.owner_.selected() == segment.index_ ? state.withChecked() : state;
            }
            juce::String getTitle() const override { return segment.getName(); }
            Segment& segment;
        };
        return std::make_unique<Handler>(*this);
    }

  private:
    SegmentedControl& owner_;
    int index_;
};

SegmentedControl::SegmentedControl() {
    setWantsKeyboardFocus(true);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

SegmentedControl::~SegmentedControl() = default;

void SegmentedControl::setSegments(const juce::StringArray& names) {
    const bool same = static_cast<int>(segments_.size()) == names.size();
    if (!same) {
        segments_.clear();
        for (int i = 0; i < names.size(); ++i) {
            segments_.push_back(std::make_unique<Segment>(*this, i));
            addAndMakeVisible(*segments_.back());
        }
    }
    for (int i = 0; i < names.size(); ++i) {
        segments_[static_cast<std::size_t>(i)]->setName(names[i]);
    }
    selected_ = std::clamp(selected_, 0, std::max(0, names.size() - 1));
    resized();
    repaint();
}

void SegmentedControl::select(int index, bool notify) {
    index = std::clamp(index, 0, std::max(0, static_cast<int>(segments_.size()) - 1));
    if (index == selected_) {
        return;
    }
    selected_ = index;
    repaint();
    if (auto* h = segments_.empty()
                      ? nullptr
                      : segments_[static_cast<std::size_t>(index)]->getAccessibilityHandler()) {
        h->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
    }
    if (notify && onChange) {
        onChange(selected_);
    }
}

juce::Rectangle<float> SegmentedControl::segmentBounds(int index) const {
    const Theme& t = themeOf(*this);
    const auto inner = getLocalBounds().toFloat().reduced(
        static_cast<float>(std::max(0, t.controls.segmentedInset)));
    const int n = std::max(1, static_cast<int>(segments_.size()));
    // The picked one fills its share right to the edges, unless the theme sets it in.
    const float gap = t.controls.segmentedInset > 0 ? 2.0F : 0.0F;
    const float w = (inner.getWidth() - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
    return {inner.getX() + static_cast<float>(index) * (w + gap), inner.getY(), w,
            inner.getHeight()};
}

int SegmentedControl::segmentAt(juce::Point<int> p) const {
    for (int i = 0; i < static_cast<int>(segments_.size()); ++i) {
        if (segmentBounds(i).expanded(1.0F).contains(p.toFloat())) {
            return i;
        }
    }
    return -1;
}

void SegmentedControl::resized() {
    for (int i = 0; i < static_cast<int>(segments_.size()); ++i) {
        segments_[static_cast<std::size_t>(i)]->setBounds(segmentBounds(i).toNearestInt());
    }
}

void SegmentedControl::paint(juce::Graphics& g) {
    const Theme& t = themeOf(*this);
    const SkinLookAndFeel& s = skinOf(*this);
    const float alpha = isEnabled() ? 1.0F : 0.5F;
    const auto track = getLocalBounds().toFloat();
    {
        juce::Graphics::ScopedSaveState keep(g);
        juce::Path clip; // the picked segment takes the track's rounded corners
        clip.addRoundedRectangle(track, t.radii.track);
        g.reduceClipRegion(clip);
        g.setColour(t.sunken.withMultipliedAlpha(alpha));
        g.fillRect(track);
        if (!segments_.empty()) {
            fillGlass(g, segmentBounds(selected_), t.radii.segment, t.accent, t.accentGlass, alpha);
        }
    }
    const bool glass = isGlass(t.surface, t.surfaceGlass);
    strokeRim(g, track, t.radii.track,
              (glass ? t.surfaceGlass.rimTop : t.divider).withMultipliedAlpha(alpha),
              (glass ? t.surfaceGlass.rimBottom : t.divider).withMultipliedAlpha(alpha));
    g.setFont(s.uiFont(t.type.segment - (s.compact() ? 0.5F : 0.0F), 600));
    for (int i = 0; i < static_cast<int>(segments_.size()); ++i) {
        const bool lit = i == hover_ && isEnabled();
        const juce::Colour words = i == selected_ ? t.onAccent : lit ? t.text : t.text2;
        g.setColour(words.withMultipliedAlpha(alpha));
        g.drawText(segments_[static_cast<std::size_t>(i)]->getName(), segmentBounds(i),
                   juce::Justification::centred, true);
    }
}

bool SegmentedControl::keyPressed(const juce::KeyPress& key) {
    const int n = static_cast<int>(segments_.size());
    if (n == 0) {
        return false;
    }
    if (key.isKeyCode(juce::KeyPress::leftKey) || key.isKeyCode(juce::KeyPress::upKey)) {
        select((selected_ + n - 1) % n, true);
        return true;
    }
    if (key.isKeyCode(juce::KeyPress::rightKey) || key.isKeyCode(juce::KeyPress::downKey)) {
        select((selected_ + 1) % n, true);
        return true;
    }
    if (key.isKeyCode(juce::KeyPress::homeKey)) {
        select(0, true);
        return true;
    }
    if (key.isKeyCode(juce::KeyPress::endKey)) {
        select(n - 1, true);
        return true;
    }
    return false;
}

void SegmentedControl::mouseDown(const juce::MouseEvent& e) {
    if (const int i = segmentAt(e.getPosition()); i >= 0 && isEnabled()) {
        select(i, true);
    }
}

void SegmentedControl::mouseMove(const juce::MouseEvent& e) {
    if (const int i = segmentAt(e.getPosition()); i != hover_) {
        hover_ = i;
        repaint();
    }
}

void SegmentedControl::mouseExit(const juce::MouseEvent&) {
    hover_ = -1;
    repaint();
}

void SegmentedControl::focusGained(FocusChangeType) {
    repaint();
}

void SegmentedControl::focusLost(FocusChangeType) {
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> SegmentedControl::createAccessibilityHandler() {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
}

} // namespace afterglow::juce_adapter::detail
