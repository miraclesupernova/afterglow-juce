// themeIssues() and contrastIssues(): the window's colour pairs held to WCAG 2.2 AA, as the
// design's reference checks them (the design spec's tokens.py checks()). Included by
// afterglow_juce.cpp.

namespace afterglow::juce_adapter {

std::vector<ContrastIssue> themeIssues(const Theme& t) {
    constexpr double words = 4.5;   // 1.4.3: words, at the window's sizes
    constexpr double control = 3.0; // 1.4.11: what shows a control and its state
    struct Pair {
        const char* what;
        juce::Colour fg, bg;
        double needed;
    };
    const Pair pairs[] = {
        {"text on bg", t.text, t.bg, words},
        {"text on surface", t.text, t.surface, words},
        {"text-2 on bg", t.text2, t.bg, words},
        {"text-2 on surface", t.text2, t.surface, words},
        {"placeholder on field", t.placeholder, t.field, words},
        {"on-accent on accent", t.onAccent, t.accent, words},
        {"link on bg", t.accentText, t.bg, words},
        {"link on surface", t.accentText, t.surface, words},
        {"Powered by link on bg", t.link, t.bg, words},
        {"control border on bg", t.border, t.bg, control},
        {"control border on surface", t.border, t.surface, control},
        {"control border on field", t.border, t.field, control},
        {"focus ring on bg", t.focus, t.bg, control},
        {"accent edge on bg", t.accentEdge, t.bg, control},
        {"ok on ok-bg", t.ok.fg, t.ok.bg, words},
        {"warn on warn-bg", t.warn.fg, t.warn.bg, words},
        {"bad on bad-bg", t.bad.fg, t.bad.bg, words},
        {"info on info-bg", t.info.fg, t.info.bg, words},
        {"ok on bg", t.ok.fg, t.bg, words},
        {"bad on bg", t.bad.fg, t.bg, words},
        {"bad on field", t.bad.fg, t.field, words},
        {"info on bg", t.info.fg, t.bg, words},
        {"warn on bg", t.warn.fg, t.bg, words},
        {"on-danger on danger fill", t.onDanger, t.dangerFill, words},
        {"text on raised", t.text, t.raised, words},
        {"text-2 on raised", t.text2, t.raised, words},
        {"text-2 on sunken", t.text2, t.sunken, words},
        {"accent icon on accent-bg", t.accentText, t.accentBg, control},
        {"text on accent-bg", t.text, t.accentBg, words},
        {"text on ok-bg", t.text, t.ok.bg, words},
        {"text on warn-bg", t.text, t.warn.bg, words},
        {"text on bad-bg", t.text, t.bad.bg, words},
        {"text on info-bg", t.text, t.info.bg, words},
        {"bad on raised", t.bad.fg, t.raised, words},
        {"check on checkbox", t.onEdge, t.accentEdge, words},
        {"text-2 on field", t.text2, t.field, words},
        {"logo letter on logo tile", t.logoFg, t.logoBg, control}, // large text: 3:1
    };
    std::vector<ContrastIssue> out;
    for (const auto& pair : pairs) {
        const double ratio = contrastRatio(pair.fg, pair.bg);
        if (ratio < pair.needed) {
            out.push_back({pair.what, pair.fg, pair.bg, ratio, pair.needed});
        }
    }
    return out;
}

std::vector<ContrastIssue> contrastIssues(const Branding& branding) {
    return themeIssues(themeFor(branding));
}

} // namespace afterglow::juce_adapter
