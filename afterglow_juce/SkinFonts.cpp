// SkinLookAndFeel's type: the system's UI font (San Francisco on macOS, Segoe UI on Windows)
// or the plugin's, at the design's weights, and the system's monospaced font for serials and
// codes. Nothing is embedded. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

/// The system's UI family: San Francisco on macOS (its CoreText name), Segoe UI on Windows,
/// JUCE's default sans serif elsewhere.
juce::String systemUiFamily() {
#if JUCE_MAC
    return ".AppleSystemUIFont";
#elif JUCE_WINDOWS
    return "Segoe UI";
#else
    return juce::Font::getDefaultSansSerifFontName();
#endif
}

juce::String systemMonoFamily() {
#if JUCE_MAC
    return "Menlo";
#elif JUCE_WINDOWS
    return "Consolas";
#else
    return juce::Font::getDefaultMonospacedFontName();
#endif
}

/// The style names a weight goes by, best first. 500 falls back to 400, 600 to bold.
const juce::StringArray& styleNames(int weight) {
    static const juce::StringArray regular{"Regular", "Roman", "Book", "Normal", "Plain"};
    static const juce::StringArray medium{"Medium", "Regular", "Roman", "Book", "Normal"};
    static const juce::StringArray semibold{"Semibold", "SemiBold", "Semi Bold", "Demi Bold",
                                            "DemiBold", "Demibold", "Bold"};
    return weight >= 600 ? semibold : weight >= 500 ? medium : regular;
}

/// The family's style for a weight, from those it has; empty when it lists none of them.
juce::String styleFor(const juce::String& family, int weight) {
    static std::map<juce::String, juce::StringArray> known; // listing styles asks the system
    auto it = known.find(family);
    if (it == known.end()) {
        it = known.emplace(family, juce::Font::findAllTypefaceStyles(family)).first;
    }
    for (const auto& name : styleNames(weight)) {
        if (it->second.contains(name, true)) {
            return name;
        }
    }
    return {};
}

// Sizes are the design's, as CSS gives them: the em, not JUCE's ascent plus descent.
juce::Font familyFont(const juce::String& family, float size, int weight) {
    const juce::String style = styleFor(family, weight);
    if (style.isNotEmpty()) {
        // Held by its typeface, not its names: a TextLayout looks a family up again by name,
        // and the system font's hidden name finds only its regular face that way.
        const auto named = compat::font(family, style, size);
        return compat::font(named.getTypefacePtr(), size).withPointHeight(size);
    }
    // A family that lists no styles (the system font on some systems): bold for semibold.
    const auto listed =
        compat::font(family, size, weight >= 600 ? juce::Font::bold : juce::Font::plain);
    // A family the system doesn't have (a plugin's Avenir Next on Windows): JUCE 8.0.0 and
    // 8.0.1 on Windows give it no typeface at all, and then crash measuring it (Font::getHeight
    // reads the missing typeface); other JUCE versions and systems substitute a font they have.
    // The system's UI font stands in instead.
    if (listed.getTypefacePtr() == nullptr && family != systemUiFamily()) {
        return familyFont(systemUiFamily(), size, weight);
    }
    return listed.withPointHeight(size);
}

juce::Font typefaceFont(const juce::Typeface::Ptr& typeface, float size) {
    return compat::font(typeface, size).withPointHeight(size);
}

#if JUCE_MAC && JUCE_MAJOR_VERSION >= 9
/// The San Francisco weights and sizes made so far (systemFont()), released with JUCE's other
/// singletons.
class SystemFonts : public juce::DeletedAtShutdown {
  public:
    ~SystemFonts() override { clearSingletonInstance(); }
    std::map<std::pair<int, int>, juce::Typeface::Ptr> made;
    JUCE_DECLARE_SINGLETON(SystemFonts, false)
};
JUCE_IMPLEMENT_SINGLETON(SystemFonts)

/// San Francisco at a weight and size. macOS ships it as one variable font that names no
/// styles JUCE can pick, so its weight and optical size are set on the font's axes: the text
/// cut under 20 points, the display cut above, as macOS itself draws them. Null when the
/// system font has no such axes.
juce::Typeface::Ptr systemFont(float size, int weight) {
    auto& made = SystemFonts::getInstance()->made;
    const auto key = std::make_pair(weight, juce::roundToInt(size));
    if (const auto it = made.find(key); it != made.end()) {
        return it->second;
    }
    juce::Typeface::Ptr result;
    const auto base =
        juce::Font(juce::FontOptions(systemUiFamily(), size, juce::Font::plain)).getTypefacePtr();
    if (base != nullptr) {
        const auto axes = base->getSupportedVariables();
        const auto has = [&axes](juce::FontFeatureTag tag) {
            return std::any_of(axes.begin(), axes.end(), [tag](juce::FontFeatureTag a) {
                return a.getTag() == tag.getTag();
            });
        };
        if (has("wght")) {
            std::vector<juce::FontVariableSetting> settings{
                juce::FontVariableSetting("wght", static_cast<float>(weight))};
            if (has("opsz")) {
                settings.emplace_back("opsz", size);
            }
            result = base->cloneWithVariableSettings(settings);
        }
    }
    made.emplace(key, result);
    return result;
}
#endif

} // namespace

juce::Font SkinLookAndFeel::uiFont(float size, int weight) const {
    const Branding::FontFace& f = fonts_.body;
    if (f.typeface != nullptr) {
        return typefaceFont(f.typeface, size);
    }
    if (f.family.isNotEmpty()) {
        return familyFont(f.family, size, weight);
    }
#if JUCE_MAC && JUCE_MAJOR_VERSION >= 9
    if (auto sf = systemFont(size, weight); sf != nullptr) {
        return compat::font(sf, size).withPointHeight(size);
    }
#endif
    return familyFont(systemUiFamily(), size, weight);
}

juce::Font SkinLookAndFeel::monoFont(float size, int weight) const {
    return familyFont(systemMonoFamily(), size, weight);
}

juce::Font SkinLookAndFeel::font(TextRole role) const {
    const Theme::Type& t = theme_.type;
    const Branding::Fonts& f = fonts_;
    // The headline's typeface, else body's.
    const auto heading = [this, &f](float size) {
        if (f.headline.typeface != nullptr) {
            return typefaceFont(f.headline.typeface, size);
        }
        if (f.headline.family.isNotEmpty()) {
            return familyFont(f.headline.family, size, 600);
        }
        return uiFont(size, 600);
    };
    switch (role) {
    case TextRole::headline:
        return heading(t.headline).withExtraKerningFactor(-0.01F);
    case TextRole::code:
        return monoFont(t.code, 600).withExtraKerningFactor(0.08F);
    case TextRole::body:
        return uiFont(t.body, 400);
    case TextRole::caption:
        return uiFont(t.caption, 400);
    case TextRole::section:
        return heading(t.section);
    case TextRole::title:
        return heading(t.title);
    case TextRole::eyebrow:
        return uiFont(t.caption, 500);
    case TextRole::mono:
        return monoFont(t.mono).withExtraKerningFactor(0.02F);
    case TextRole::strong:
        return uiFont(t.body, 600);
    }
    return uiFont(t.body, 400);
}

int SkinLookAndFeel::lineHeight(TextRole role) {
    switch (role) {
    case TextRole::headline:
        return 28;
    case TextRole::code:
        return 40;
    case TextRole::title:
        return 22;
    case TextRole::caption:
    case TextRole::eyebrow:
        return 16;
    case TextRole::body:
    case TextRole::section:
    case TextRole::mono:
    case TextRole::strong:
        return 20;
    }
    return 20;
}

juce::Font SkinLookAndFeel::buttonFont(const juce::Button& button) const {
    const bool small = buttonSmall(button);
    const float size = small ? theme_.type.smallButton : theme_.type.button;
    const ButtonRole role = buttonRole(button);
    const int weight = role == ButtonRole::primary || role == ButtonRole::dangerFilled ? 600 : 500;
    const Branding::FontFace& b = fonts_.buttons;
    if (b.typeface != nullptr) {
        return typefaceFont(b.typeface, size);
    }
    if (b.family.isNotEmpty()) {
        return familyFont(b.family, size, weight);
    }
    return uiFont(size, weight);
}

} // namespace afterglow::juce_adapter
