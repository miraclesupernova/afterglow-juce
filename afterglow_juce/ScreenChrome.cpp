// What the SDK's windows share around their bodies: the frame, the header, the Powered by line
// and notices. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter::detail {
namespace {

int lerp(int a, int b, float t) {
    return juce::roundToInt(static_cast<float>(a) + static_cast<float>(b - a) * t);
}

} // namespace

ScreenFrame screenFrame(const Theme& theme, int width, int height, int maxColumn) {
    const float tall = std::clamp(static_cast<float>(height - 380) / 120.0F, 0.0F, 1.0F);
    const float big =
        std::min(tall, std::clamp(static_cast<float>(width - 440) / 80.0F, 0.0F, 1.0F));
    const Theme::Frame& c = theme.compact;
    const Theme::Frame& r = theme.roomy;
    ScreenFrame f;
    f.pad = lerp(c.pad, r.pad, big);
    f.headerGap = lerp(c.headerGap, r.headerGap, tall);
    f.footer = lerp(c.footer, r.footer, tall);
    f.footerGap = lerp(c.footerGap, r.footerGap, tall);
    f.section = lerp(c.section, r.section, tall);
    f.row = lerp(c.row, r.row, tall);
    f.top = lerp(c.top, r.top, big);
    f.logo = theme.controls.logo - lerp(4, 0, big);
    f.tabs = theme.controls.segmentedHeight - lerp(2, 0, tall);
    f.cardX = lerp(14, 16, big);
    f.cardTop = lerp(11, 14, tall);
    f.cardBottom = lerp(13, 16, tall);
    f.compact = big < 0.5F;
    const int top = f.top + f.logo + f.headerGap;
    const int bottom = height - f.footer - f.footerGap;
    const int w = std::min(width - 2 * f.pad, maxColumn);
    f.body = {(width - w) / 2, top, w, std::max(0, bottom - top)};
    return f;
}

ScreenFrame tightened(ScreenFrame f) {
    f.tight = true;
    f.section = std::min(f.section, 7);
    f.row = std::min(f.row, 6);
    f.cardTop = std::min(f.cardTop, 9);
    f.cardBottom = std::min(f.cardBottom, 10);
    return f;
}

juce::String productNameOf(const Branding& branding) {
    if (branding.productName.isNotEmpty()) {
        return branding.productName;
    }
#ifdef JucePlugin_Name
    return JucePlugin_Name;
#else
    return {};
#endif
}

juce::String productVersionOf(const Branding& branding) {
    if (branding.productVersion.isNotEmpty()) {
        return branding.productVersion;
    }
#ifdef JucePlugin_VersionString
    return JucePlugin_VersionString;
#else
    return {};
#endif
}

juce::String eyebrowWords(const Branding& branding, const ScreenText& t) {
    const juce::String product = productNameOf(branding);
    const juce::String version = productVersionOf(branding);
    if (version.isEmpty()) {
        return product;
    }
    return product.isEmpty()
               ? t(Msg::EyebrowVersion, {{"version", version}})
               : t(Msg::EyebrowProductVersion, {{"product", product}, {"version", version}});
}

bool isTestBuild() {
    try {
        return keyMode(pluginConfig().api.publishableKey) == "test";
    } catch (...) { // the plugin's own code: the controller reports a config that fails
        return false;
    }
}

TestModeMark::TestModeMark() : ScreenLabel(TextRole::Caption, true) {}

juce::Font TestModeMark::font() const {
    return skinOf(*this).uiFont(11.0F, 600);
}

int TestModeMark::bestWidth() const {
    return juce::roundToInt(std::ceil(compat::textWidth(font(), getText()))) + 14;
}

void TestModeMark::paint(juce::Graphics& g) {
    const Theme& t = themeOf(*this);
    const auto box = getLocalBounds().toFloat();
    const juce::Colour fill = t.bg.withAlpha(1.0F).overlaidWith(t.warn.bg);
    juce::Colour ink = t.text.withAlpha(1.0F);
    if (contrastRatio(ink, fill) < 4.5) { // a theme's colours can't hide it
        const auto on = [&fill](juce::Colour c) { return contrastRatio(c, fill); };
        ink = on(juce::Colours::black) > on(juce::Colours::white) ? juce::Colours::black
                                                                  : juce::Colours::white;
    }
    constexpr float radius = 5.0F;
    g.setColour(fill);
    g.fillRoundedRectangle(box, radius);
    g.setColour(t.warn.fg.withAlpha(0.6F));
    g.drawRoundedRectangle(box.reduced(0.5F), radius, 1.0F);
    g.setColour(ink);
    g.setFont(font());
    g.drawText(getText(), box, juce::Justification::centred, false);
}

juce::Rectangle<int> placeHeader(const ScreenFrame& f, int width, ScreenLabel& eyebrow,
                                 ScreenLabel& headline, TestModeMark* mark) {
    const int logo = f.logo;
    const int x = f.pad + logo + 14;
    const int w = width - f.pad - x;
    // The headline at the same y in every state: one line, cut short with an ellipsis. The
    // product line and the headline together are the logo's height; with no product line the
    // headline alone is centred on the logo, not left at its foot.
    const int headlineH = SkinLookAndFeel::lineHeight(TextRole::Headline);
    const int eyebrowH = logo - headlineH;
    eyebrow.setBounds(x, f.top, w, eyebrowH);
    const bool marked = mark != nullptr && mark->isVisible();
    if (marked) { // after the product line, which gives way, or in its place
        constexpr int gap = 8;
        const int markW = std::min(mark->bestWidth(), w);
        const int words =
            eyebrow.isVisible() ? std::min(eyebrow.naturalWidth(), w - markW - gap) : 0;
        eyebrow.setBounds(x, f.top, std::max(0, words), eyebrowH);
        mark->setBounds(words > 0 ? x + words + gap : x, f.top, markW,
                        std::min(eyebrowH, TestModeMark::kHeight));
    }
    const int top =
        eyebrow.isVisible() || marked ? f.top + eyebrowH : f.top + (logo - headlineH) / 2;
    headline.setBounds(x, top, w, headlineH);
    return {f.pad, f.top, logo, logo};
}

void LogoTile::paint(juce::Graphics& g, juce::Rectangle<float> tile, const SkinLookAndFeel& skin,
                     const Branding& branding) {
    const Theme& t = skin.theme();
    // The icon's pixels for the tile's: 46 on a standard display, 92 on a Retina one.
    const int px = juce::roundToInt(
        std::ceil(tile.getWidth() * g.getInternalContext().getPhysicalPixelScaleFactor()));
    if (px_ != px || tile_ != tile) {
        layOut(tile, px, skin, branding);
    }
    {
        juce::Graphics::ScopedSaveState keep(g);
        juce::Path clip;
        clip.addRoundedRectangle(tile, t.radii.logo);
        g.reduceClipRegion(clip);
        if (logo_.drawable != nullptr) {
            logo_.drawable->drawWithin(g, tile, juce::RectanglePlacement::centred, 1.0F);
        } else if (logo_.icon.isValid()) {
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImage(logo_.icon, tile, juce::RectanglePlacement::centred);
        } else {
            const bool accented = t.logoBg == t.accentGlass.of;
            fillGlass(g, tile, t.radii.logo, t.logoBg, accented ? t.accentGlass : t.raisedGlass);
            if (logo_.letter.isEmpty()) { // no name to show: a waveform
                drawIcon(g, Icon::Wave, tile.withSizeKeepingCentre(22.0F, 22.0F), t.logoFg, 2.0F);
            } else {
                g.setColour(t.logoFg);
                letter_.draw(g);
            }
        }
    }
    const bool picture = logo_.drawable != nullptr || logo_.icon.isValid();
    if (!picture && isGlass(t.surface, t.surfaceGlass)) {
        strokeRim(g, tile, t.radii.logo, t.surfaceGlass.rimTop, t.surfaceGlass.rimBottom);
    } else { // a hairline inside, on any picture
        const auto line = juce::Colour::fromFloatRGBA(0.5F, 0.5F, 0.5F, 0.18F);
        strokeRim(g, tile, t.radii.logo, line, line);
    }
}

void LogoTile::layOut(juce::Rectangle<float> tile, int px, const SkinLookAndFeel& skin,
                      const Branding& branding) {
    ++logoTileLayouts;
    px_ = px;
    tile_ = tile;
    letter_.clear();
    logo_ = chooseLogo(
        branding.logo, buildLogo_,
        [this, px] {
            if (px != iconPx_) {
                icon_ = pluginIcon(px);
                iconPx_ = px;
            }
            return icon_;
        },
        productNameOf(branding));
    const juce::String& letter = logo_.letter;
    if (letter.isEmpty()) {
        return;
    }
    // Sized by its capitals' height, 36% of the tile's (a 22-pixel letter in 46), whatever the
    // typeface's proportions, and centred on that height rather than the line box, so the letter
    // sits in the middle.
    const juce::Font base = skin.font(TextRole::Headline).withHeight(tile.getHeight() / 2.0F);
    const auto inkOf = [](const juce::Font& f, const juce::String& s) { // the outline's bounds
        juce::GlyphArrangement a;
        a.addLineOfText(f, s, 0.0F, 0.0F);
        juce::Path outline;
        a.createPath(outline);
        return outline.getBounds();
    };
    const float capHeight = inkOf(base, "H").getHeight();
    const juce::Font font =
        capHeight > 0.0F ? base.withHeight(base.getHeight() * tile.getHeight() * 0.36F / capHeight)
                         : base;
    const auto caps = inkOf(font, "H");
    const auto ink = inkOf(font, letter);
    letter_.addLineOfText(font, letter, tile.getCentreX() - ink.getCentreX(),
                          tile.getCentreY() - caps.getCentreY());
}

void paintBadge(juce::Graphics& g, juce::Rectangle<float> tile, const Theme& theme,
                juce::Colour tone, Icon icon, std::optional<float> spinner) {
    const float size = static_cast<float>(theme.controls.badge);
    const auto badge = juce::Rectangle<float>(tile.getRight() - size + 6.0F,
                                              tile.getBottom() - size + 6.0F, size, size);
    g.setColour(theme.bg);
    g.fillEllipse(badge.expanded(2.0F));
    g.setColour(tone);
    g.fillEllipse(badge);
    const auto inner = badge.withSizeKeepingCentre(13.0F, 13.0F);
    // White on a light window's deep tones, near black on a dark one's bright ones.
    const auto ink = theme.dark ? juce::Colour(0xFF100C14U) : juce::Colours::white;
    if (spinner) {
        drawSpinner(g, inner, ink, *spinner);
    } else {
        drawIcon(g, icon, inner, ink, 2.5F);
    }
}

void PoweredByLine::addTo(juce::Component& window) {
    window.addAndMakeVisible(before_);
    window.addAndMakeVisible(link);
    window.addAndMakeVisible(after_);
}

void PoweredByLine::setVisible(bool visible) {
    before_.setVisible(visible);
    link.setVisible(visible);
    after_.setVisible(visible);
}

void PoweredByLine::setText(const ScreenText& text) {
    // ScreenText refuses a translation without the name, so it is always there; were it not,
    // the whole sentence would go before the link.
    const juce::String badge = text(Msg::BadgePoweredBy);
    const juce::String name = "{afterglow}";
    const int at = badge.indexOf(name);
    before_.setWords(at < 0 ? badge : badge.substring(0, at));
    after_.setWords(at < 0 ? juce::String() : badge.substring(at + name.length()));
}

void PoweredByLine::applyColours(const SkinLookAndFeel& skin) {
    const Theme& t = skin.theme();
    before_.setColour(juce::Label::textColourId, t.text2);
    after_.setColour(juce::Label::textColourId, t.text2);
    link.setBaseFont(skin.uiFont(t.type.caption - (skin.compact() ? 0.5F : 0.0F), 600));
    // The skin's theme, derived once per branding: deriving it again here would run the
    // plugin's adjustTheme, and read the system's appearance, on every refresh.
    link.setColours(t.link, t.link.interpolatedWith(t.text, 0.5F));
}

int PoweredByLine::place(int right, int y, int linkHeight) {
    const auto width = [](ScreenLabel& l) { return l.getText().isEmpty() ? 0 : l.naturalWidth(); };
    const int after = width(after_);
    const int line = SkinLookAndFeel::lineHeight(TextRole::Caption);
    const int top = y + (linkHeight - line) / 2;
    after_.setBounds(right - after, top, after, line);
    right -= after;
    const int name = link.textWidth() + 4;
    link.setBounds(right - name, y, name, linkHeight);
    right -= name;
    const int before = width(before_);
    before_.setBounds(right - before, top, before, line);
    return right - before;
}

void paintToneBox(juce::Graphics& g, juce::Rectangle<int> area, const Theme& theme,
                  const Theme::Tone& tone, Icon icon, int pad) {
    const auto box = area.toFloat();
    fillGlass(g, box, theme.radii.card, tone.bg, tone.glass);
    strokeRim(g, box, theme.radii.card, tone.line, tone.line);
    const auto iconBox = juce::Rectangle<int>(area.getX() + kNoticePadX, area.getY() + pad + 1,
                                              kNoticeIcon, kNoticeIcon)
                             .toFloat();
    drawIcon(g, icon, iconBox, tone.fg, 1.8F);
}

void paintButtonShadows(juce::Graphics& g, const juce::Component& window, const Theme& t) {
    if (t.buttonShadow.colour.isTransparent()) {
        return;
    }
    for (auto* c : window.getChildren()) {
        auto* b = dynamic_cast<juce::TextButton*>(c);
        if (b == nullptr || !b->isVisible() || !b->isEnabled() ||
            buttonRole(*b) == ButtonRole::Link) {
            continue;
        }
        juce::Path p;
        p.addRoundedRectangle(b->getBounds().toFloat(), t.radii.control);
        juce::DropShadow(t.buttonShadow.colour, t.buttonShadow.radius, t.buttonShadow.offset)
            .drawForPath(g, p);
    }
}

} // namespace afterglow::juce_adapter::detail
