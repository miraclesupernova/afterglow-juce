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

/// The system's Japanese family: Hiragino Sans on macOS, Yu Gothic UI on Windows (Meiryo UI
/// where it is missing), the first known one on Linux. The system's UI font has no kana, and
/// a fallback the system picks may draw kanji in their Chinese forms on a computer whose own
/// language isn't Japanese.
const juce::String& japaneseFamily() {
    static const juce::String family = [] {
#if JUCE_MAC
        const juce::StringArray known{"Hiragino Sans", "Hiragino Kaku Gothic ProN"};
#elif JUCE_WINDOWS
        const juce::StringArray known{"Yu Gothic UI", "Meiryo UI", "Meiryo", "MS UI Gothic"};
#else
        const juce::StringArray known{"Noto Sans CJK JP", "Noto Sans JP", "Source Han Sans JP",
                                      "IPAexGothic",      "IPAPGothic",   "TakaoPGothic",
                                      "VL PGothic"};
#endif
        const auto installed = juce::Font::findAllTypefaceNames();
        for (const auto& name : known) {
            if (installed.contains(name)) {
                return name;
            }
        }
        return systemUiFamily();
    }();
    return family;
}

/// The style names a weight goes by, best first. 500 falls back to 400, 600 to bold. W3 to W6
/// are Hiragino's.
const juce::StringArray& styleNames(int weight) {
    static const juce::StringArray regular{"Regular", "Roman", "Book", "Normal", "Plain", "W3"};
    static const juce::StringArray medium{"Medium", "W4", "Regular", "Roman", "Book", "Normal"};
    static const juce::StringArray semibold{"Semibold", "SemiBold", "Semi Bold", "Demi Bold",
                                            "DemiBold", "Demibold", "W6",        "Bold"};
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
        return compat::sized(compat::font(named.getTypefacePtr(), size), size);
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
    return compat::sized(listed, size);
}

juce::Font typefaceFont(const juce::Typeface::Ptr& typeface, float size) {
    return compat::sized(compat::font(typeface, size), size);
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

/// The plugin's own font, or the system's Japanese one when the words are Japanese and the
/// plugin's has no kana. The whole text changes font, not its missing characters alone: those
/// JUCE would draw in the family's thinnest weight, and on lines of another height.
juce::Font SkinLookAndFeel::withJapanese(const juce::Font& font, float size, int weight) const {
    static const juce::String kana = juce::String::fromUTF8("\xE3\x81\x82");
    return !japanese_ || compat::draws(font, kana) ? font
                                                   : familyFont(japaneseFamily(), size, weight);
}

juce::Font SkinLookAndFeel::uiFont(float size, int weight) const {
    const Branding::FontFace& f = fonts_.body;
    if (f.typeface != nullptr) {
        return withJapanese(typefaceFont(f.typeface, size), size, weight);
    }
    if (f.family.isNotEmpty()) {
        return withJapanese(familyFont(f.family, size, weight), size, weight);
    }
    if (japanese_) {
        return familyFont(japaneseFamily(), size, weight);
    }
#if JUCE_MAC && JUCE_MAJOR_VERSION >= 9
    if (auto sf = systemFont(size, weight); sf != nullptr) {
        return compat::sized(compat::font(sf, size), size);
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
    const float less = compact_ ? 0.5F : 0.0F; // near the window's smallest
    // The headline's typeface, else body's.
    const auto heading = [this, &f](float size) {
        if (f.headline.typeface != nullptr) {
            return withJapanese(typefaceFont(f.headline.typeface, size), size, 600);
        }
        if (f.headline.family.isNotEmpty()) {
            return withJapanese(familyFont(f.headline.family, size, 600), size, 600);
        }
        return uiFont(size, 600);
    };
    switch (role) {
    case TextRole::Headline:
        return heading(t.headline).withExtraKerningFactor(-0.01F);
    case TextRole::Code:
        return monoFont(compact_ ? t.code - 5.0F : t.code, 600).withExtraKerningFactor(0.03F);
    case TextRole::Body:
        return uiFont(t.body - less, 400);
    case TextRole::Caption:
    case TextRole::Eyebrow:
        return uiFont(t.caption - less, 400);
    case TextRole::Section:
        return heading(t.section - less);
    case TextRole::Title:
        return heading(t.title);
    case TextRole::Mono:
        return monoFont(t.mono - less);
    case TextRole::Strong:
        return uiFont(t.body - less, 600);
    }
    return uiFont(t.body, 400);
}

int SkinLookAndFeel::lineHeight(TextRole role) {
    switch (role) {
    case TextRole::Headline:
        return 26;
    case TextRole::Code:
        return 43;
    case TextRole::Title:
        return 24;
    case TextRole::Caption:
    case TextRole::Eyebrow:
        return 19;
    case TextRole::Body:
    case TextRole::Section:
    case TextRole::Mono:
    case TextRole::Strong:
        return 20;
    }
    return 20;
}

int SkinLookAndFeel::linePitch(TextRole role) const {
    const int roomy = lineHeight(role);
    if (!compact_) {
        return roomy;
    }
    switch (role) {
    case TextRole::Code:
        return 32;
    case TextRole::Caption:
    case TextRole::Eyebrow:
        return 18;
    case TextRole::Headline:
    case TextRole::Title:
    case TextRole::Body:
    case TextRole::Section:
    case TextRole::Mono:
    case TextRole::Strong:
        return roomy;
    }
    return roomy;
}

juce::Font SkinLookAndFeel::buttonFont(const juce::Button& button) const {
    const bool isSmall = buttonSmall(button);
    const float size =
        isSmall ? theme_.type.smallButton : theme_.type.button - (compact_ ? 0.5F : 0.0F);
    constexpr int weight = 600;
    const Branding::FontFace& b = fonts_.buttons;
    if (b.typeface != nullptr) {
        return withJapanese(typefaceFont(b.typeface, size), size, weight);
    }
    if (b.family.isNotEmpty()) {
        return withJapanese(familyFont(b.family, size, weight), size, weight);
    }
    return uiFont(size, weight);
}

} // namespace afterglow::juce_adapter
