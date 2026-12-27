// SkinLookAndFeel: buttons, fields, tick boxes and the focus ring. Its type is in
// SkinFonts.cpp. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

constexpr const char* kRoleProperty = "afterglowButtonRole";
constexpr const char* kIconProperty = "afterglowButtonIcon";
constexpr const char* kSmallProperty = "afterglowButtonSmall";
constexpr const char* kBusyProperty = "afterglowButtonBusy";
constexpr const char* kTurnProperty = "afterglowSpinnerTurn"; // thousandths of a turn
constexpr int kBoxGap = 9;                                    ///< Between a tick box and its words.
constexpr const char* kErrorProperty = "afterglowFieldError";

int intProperty(const juce::Component& c, const char* name, int otherwise) {
    const juce::var* v = c.getProperties().getVarPointer(name);
    return v == nullptr ? otherwise : static_cast<int>(*v);
}

void setProperty(juce::Component& c, const char* name, int value) {
    if (intProperty(c, name, -1) != value) {
        c.getProperties().set(name, value);
        c.repaint();
    }
}

/// The theme a palette of SDK 0.9.1 stands for: the neutral theme of its lightness, with the
/// palette's colours in their slots.
Theme themeOf(const skin::Palette& p) {
    const juce::Colour bg(p.bg);
    Theme t = deriveTheme(bg.getPerceivedBrightness() < 0.5F ? Branding::Appearance::Dark
                                                             : Branding::Appearance::Light,
                          juce::Colour(p.primary));
    t.bg = bg;
    t.field = juce::Colour(p.surface);
    t.raised = juce::Colour(p.raised);
    t.sunken = juce::Colour(p.sunken);
    t.border = juce::Colour(p.line);
    t.text = juce::Colour(p.text);
    t.text2 = juce::Colour(p.muted);
    t.placeholder = juce::Colour(p.muted);
    t.onAccent = juce::Colour(p.onPrimary);
    // The main button in its three, flat, its outline the derived one only where it needs that.
    t.accent = juce::Colour(p.primary);
    t.accentHover = juce::Colour(p.primaryHover);
    t.accentPress = juce::Colour(p.primaryActive);
    t.accentGlass = {};
    if (contrastRatio(t.accent, bg) >= 3.0) {
        t.accentEdge = t.accent;
        t.onEdge = t.onAccent;
    }
    t.focus = juce::Colour(p.focus);
    t.surface = t.sheet = t.field; // the palette's one surface, flat
    return t;
}

} // namespace

void setButtonRole(juce::Button& button, ButtonRole role) {
    setProperty(button, kRoleProperty, static_cast<int>(role));
}
ButtonRole buttonRole(const juce::Button& button) {
    return static_cast<ButtonRole>(
        intProperty(button, kRoleProperty, static_cast<int>(ButtonRole::Secondary)));
}
void setButtonIcon(juce::Button& button, Icon icon) {
    setProperty(button, kIconProperty, static_cast<int>(icon));
}
Icon buttonIcon(const juce::Button& button) {
    return static_cast<Icon>(intProperty(button, kIconProperty, 0));
}
void setButtonSmall(juce::Button& button, bool small) {
    setProperty(button, kSmallProperty, small ? 1 : 0);
}
bool buttonSmall(const juce::Button& button) {
    return intProperty(button, kSmallProperty, 0) != 0;
}
void setButtonBusy(juce::Button& button, bool busy) {
    setProperty(button, kBusyProperty, busy ? 1 : 0);
}
bool buttonBusy(const juce::Button& button) {
    return intProperty(button, kBusyProperty, 0) != 0;
}
void setSpinnerTurn(juce::Button& button, float turn) {
    setProperty(button, kTurnProperty, juce::roundToInt(turn * 1000.0F));
}
void setFieldError(juce::TextEditor& field, bool error) {
    setProperty(field, kErrorProperty, error ? 1 : 0);
}
bool fieldError(const juce::TextEditor& field) {
    return intProperty(field, kErrorProperty, 0) != 0;
}

SkinLookAndFeel::SkinLookAndFeel() : SkinLookAndFeel(Branding{}) {}

SkinLookAndFeel::SkinLookAndFeel(const Branding& branding)
    : SkinLookAndFeel(themeFor(branding), branding) {}

SkinLookAndFeel::SkinLookAndFeel(const Theme& theme, const Branding& branding)
    : theme_(theme), fonts_(branding.fonts), palette_(detail::paletteOf(theme)) {
    setColours();
}

SkinLookAndFeel::SkinLookAndFeel(const skin::Palette& palette)
    : theme_(themeOf(palette)), palette_(palette) {
    setColours();
}

void SkinLookAndFeel::setColours() {
    const Theme& t = theme_;
    setColour(juce::ResizableWindow::backgroundColourId, t.bg);
    setColour(juce::Label::textColourId, t.text);
    setColour(juce::TextButton::buttonColourId, t.raised);
    setColour(juce::TextButton::buttonOnColourId, t.accent);
    setColour(juce::TextButton::textColourOffId, t.text);
    setColour(juce::TextButton::textColourOnId, t.onAccent);
    setColour(juce::TextEditor::backgroundColourId, t.field);
    setColour(juce::TextEditor::textColourId, t.text);
    setColour(juce::TextEditor::outlineColourId, t.border);
    setColour(juce::TextEditor::focusedOutlineColourId, t.focus);
    setColour(juce::TextEditor::highlightColourId, t.accentText.withAlpha(0.35F));
    setColour(juce::TextEditor::highlightedTextColourId, t.text);
    setColour(juce::CaretComponent::caretColourId, t.text);
    setColour(juce::ScrollBar::thumbColourId, t.border);
    setColour(juce::ToggleButton::textColourId, t.text);
    setColour(juce::ToggleButton::tickColourId, t.accentEdge);
    setColour(juce::ToggleButton::tickDisabledColourId, t.border);
    setColour(juce::TooltipWindow::backgroundColourId, t.raised);
    setColour(juce::TooltipWindow::textColourId, t.text);
    setColour(juce::TooltipWindow::outlineColourId, t.border);
    setColour(juce::HyperlinkButton::textColourId, t.link);
}

void SkinLookAndFeel::drawFocusRing(juce::Graphics& g, juce::Rectangle<float> bounds, float radius,
                                    juce::Colour gap) const {
    if (!gap.isTransparent()) {
        g.setColour(gap);
        g.drawRoundedRectangle(bounds.expanded(1.0F), radius + 1.0F, 2.0F);
    }
    g.setColour(theme_.focus);
    g.drawRoundedRectangle(bounds.expanded(3.0F), radius + 3.0F, 2.0F);
}

float SkinLookAndFeel::focusRadius(const juce::Component& c) const {
    if (dynamic_cast<const juce::ToggleButton*>(&c) != nullptr) {
        return theme_.radii.checkbox;
    }
    if (const auto* b = dynamic_cast<const juce::Button*>(&c);
        b != nullptr && (buttonRole(*b) == ButtonRole::Link || buttonSmall(*b))) {
        return buttonSmall(*b) ? theme_.radii.smallControl : 3.0F;
    }
    if (dynamic_cast<const detail::SegmentedControl*>(&c) != nullptr) {
        return theme_.radii.track;
    }
    return theme_.radii.control;
}

juce::Font SkinLookAndFeel::getTextButtonFont(juce::TextButton& button, int) {
    return buttonFont(button);
}

int SkinLookAndFeel::getTextButtonWidthToFitText(juce::TextButton& button, int) {
    const bool small = buttonSmall(button);
    const auto& c = theme_.controls;
    const float words = compat::textWidth(buttonFont(button), button.getButtonText());
    if (buttonRole(button) == ButtonRole::Link) {
        return juce::roundToInt(std::ceil(words)) + 2;
    }
    const bool icon = buttonIcon(button) != Icon::None || buttonBusy(button);
    const int iconRoom = icon ? (small ? c.smallIcon : c.icon) + c.iconGap : 0;
    const int pad =
        small ? c.smallButtonPadX - (compact_ ? 1 : 0) : c.buttonPadX - (compact_ ? 3 : 0);
    return juce::roundToInt(std::ceil(words)) + iconRoom + 2 * pad;
}

void SkinLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                           const juce::Colour&, bool highlighted, bool down) {
    const ButtonRole role = buttonRole(button);
    if (role == ButtonRole::Link) {
        return;
    }
    const Theme& t = theme_;
    const auto bounds = button.getLocalBounds().toFloat();
    const float radius = buttonSmall(button) ? t.radii.smallControl : t.radii.control;
    const float alpha = !button.isEnabled() ? 0.45F : buttonBusy(button) ? 0.85F : 1.0F;
    // Under the pointer the whole button takes its gradient's top, pressed its foot.
    const auto fill = [&](juce::Colour colour, ThemeGlass glass, juce::Colour over,
                          juce::Colour press) {
        const bool lit = button.isEnabled() && (highlighted || down);
        if (isGlass(colour, glass)) {
            glass.top = lit && down ? glass.bottom : glass.top;
            glass.bottom = lit && !down ? glass.top : glass.bottom;
        } else if (lit) {
            colour = down ? press : over;
        }
        fillGlass(g, bounds, radius, colour, glass, alpha);
    };
    const auto filled = [&](juce::Colour colour, const ThemeGlass& glass, juce::Colour edge) {
        // A shine on its top edge; its own colour where that is flat or needs an outline.
        const bool shines = isGlass(colour, glass) && edge == colour;
        strokeRim(g, bounds, radius, (shines ? glass.rimTop : edge).withMultipliedAlpha(alpha),
                  (shines ? glass.rimBottom : edge).withMultipliedAlpha(alpha), 0.4);
    };
    const auto outlined = [&] {
        const juce::Colour edge = t.border.withMultipliedAlpha(alpha);
        strokeRim(g, bounds, radius, edge, edge);
    };
    switch (role) {
    case ButtonRole::Primary:
        fill(t.accent, t.accentGlass, t.accentHover, t.accentPress);
        filled(t.accent, t.accentGlass, t.accentEdge);
        break;
    case ButtonRole::DangerFilled: {
        const auto darker = t.dangerFill.interpolatedWith(juce::Colours::black, 0.1F);
        fill(t.dangerFill, t.dangerGlass, darker, darker);
        filled(t.dangerFill, t.dangerGlass, t.dangerFill);
        break;
    }
    case ButtonRole::Danger:
        if (isGlass(t.raised, t.raisedGlass)) { // darker than the glass, so its red words read
            const bool lit = button.isEnabled() && (highlighted || down);
            g.setColour((lit ? t.raisedGlass.bottom : t.dangerWell).withMultipliedAlpha(alpha));
            g.fillRoundedRectangle(bounds, radius);
            outlined();
            break;
        }
        [[fallthrough]];
    case ButtonRole::Secondary:
    case ButtonRole::Link:
        fill(t.raised, t.raisedGlass, t.surface, t.surface.interpolatedWith(t.text, 0.06F));
        outlined();
        break;
    }
}

void SkinLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool highlighted,
                                     bool down) {
    const ButtonRole role = buttonRole(button);
    if (role == ButtonRole::Link) {
        drawLink(g, button, button.isEnabled() && (highlighted || down));
        return;
    }
    const Theme& t = theme_;
    const juce::Colour colour = role == ButtonRole::Primary        ? t.onAccent
                                : role == ButtonRole::DangerFilled ? t.onDanger
                                : role == ButtonRole::Danger       ? t.bad.fg
                                                                   : t.text;
    const float alpha = button.isEnabled() ? 1.0F : 0.45F;
    const bool small = buttonSmall(button);
    const auto font = buttonFont(button);
    const Icon icon = buttonIcon(button);
    const bool busy = buttonBusy(button);
    const float iconSize = static_cast<float>(busy    ? 14
                                              : small ? t.controls.smallIcon
                                                      : t.controls.icon);
    const float words = compat::textWidth(font, button.getButtonText());
    const float gap = static_cast<float>(t.controls.iconGap);
    const bool hasIcon = busy || icon != Icon::None;
    const float total = words + (hasIcon ? iconSize + gap : 0.0F);
    const auto area = button.getLocalBounds().toFloat();
    float x = std::max(area.getX() + 4.0F, area.getCentreX() - total / 2.0F);
    if (hasIcon) {
        const auto box =
            juce::Rectangle<float>(x, area.getCentreY() - iconSize / 2.0F, iconSize, iconSize);
        if (busy) {
            const int stepped = intProperty(button, kTurnProperty, -1);
            const auto clock = static_cast<float>(juce::Time::getMillisecondCounter() %
                                                  static_cast<juce::uint32>(kSpinnerTurnMs)) /
                               static_cast<float>(kSpinnerTurnMs);
            const float turn = stepped >= 0 ? static_cast<float>(stepped) / 1000.0F : clock;
            drawSpinner(g, box, colour.withMultipliedAlpha(alpha),
                        prefersReducedMotion() ? 0.0F : turn * juce::MathConstants<float>::twoPi);
        } else {
            drawIcon(g, icon, box, colour.withMultipliedAlpha(alpha), 1.9F);
        }
        x += iconSize + gap;
    }
    g.setFont(font);
    g.setColour(colour.withMultipliedAlpha(alpha));
    g.drawText(button.getButtonText(),
               juce::Rectangle<float>(x, area.getY(), area.getRight() - x, area.getHeight()),
               juce::Justification::centredLeft, true);
}

void SkinLookAndFeel::drawLink(juce::Graphics& g, juce::TextButton& button, bool lit) {
    const auto font = buttonFont(button);
    const auto area = button.getLocalBounds().toFloat();
    // A colour the window gave this one: accentText reads on the window, not on every box in it.
    const juce::Colour rest = button.isColourSpecified(juce::TextButton::textColourOffId)
                                  ? button.findColour(juce::TextButton::textColourOffId)
                                  : theme_.accentText;
    const juce::Colour colour = (lit ? rest.interpolatedWith(theme_.text, 0.3F) : rest)
                                    .withMultipliedAlpha(button.isEnabled() ? 1.0F : 0.45F);
    g.setFont(font);
    g.setColour(colour);
    g.drawText(button.getButtonText(), area, juce::Justification::centredLeft, true);
    // The underline sits under the baseline, clear of the descenders.
    const float words = std::min(area.getWidth(), compat::textWidth(font, button.getButtonText()));
    const float baseline = area.getCentreY() - font.getHeight() / 2.0F + font.getAscent();
    g.fillRect(area.getX(), std::round(baseline + 3.0F), words, 1.0F);
}

void SkinLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button,
                                       bool highlighted, bool down) {
    const Theme& t = theme_;
    const auto size = static_cast<float>(t.controls.checkbox);
    const auto box = juce::Rectangle<float>(
        0.0F, std::round((static_cast<float>(button.getHeight()) - size) / 2.0F), size, size);
    const float alpha = button.isEnabled() ? 1.0F : 0.45F;
    const float radius = t.radii.checkbox;
    if (button.getToggleState()) {
        fillGlass(g, box, radius, t.accentEdge, t.accentGlass, alpha);
        drawIcon(g, Icon::Check, box.reduced(3.5F), t.onEdge.withMultipliedAlpha(alpha), 3.4F);
    } else {
        g.setColour(t.field.withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(box, radius);
        auto edge = t.border;
        if (button.isEnabled() && (highlighted || down)) {
            edge = edge.interpolatedWith(t.text, 0.4F);
        }
        g.setColour(edge.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(box.reduced(0.5F), radius - 0.5F, 1.0F);
    }
    g.setColour(t.text.withMultipliedAlpha(alpha));
    g.setFont(font(TextRole::Body));
    g.drawText(button.getButtonText(),
               button.getLocalBounds().withTrimmedLeft(juce::roundToInt(size) + kBoxGap),
               juce::Justification::centredLeft, true);
}

void SkinLookAndFeel::changeToggleButtonWidthToFitText(juce::ToggleButton& button) {
    const int words = juce::roundToInt(
        std::ceil(compat::textWidth(font(TextRole::Body), button.getButtonText())));
    button.setSize(theme_.controls.checkbox + kBoxGap + words + 2, button.getHeight());
}

void SkinLookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                               juce::TextEditor&) {
    g.setColour(theme_.field);
    g.fillRoundedRectangle(juce::Rectangle<int>(width, height).toFloat(), theme_.radii.control);
}

void SkinLookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height,
                                            juce::TextEditor& editor) {
    const auto bounds = juce::Rectangle<int>(width, height).toFloat();
    const float radius = theme_.radii.control;
    if (fieldError(editor)) { // the outline and a ring in the bad tone, 2 pixels together
        g.setColour(theme_.bad.fg);
        g.drawRoundedRectangle(bounds.reduced(1.0F), radius - 1.0F, 2.0F);
        return;
    }
    const bool focused = editor.hasKeyboardFocus(true) && !editor.isReadOnly();
    g.setColour(focused ? theme_.focus : theme_.border);
    g.drawRoundedRectangle(bounds.reduced(0.5F), radius - 0.5F, 1.0F);
}

} // namespace afterglow::juce_adapter
