// ScreenText: the screens' words and their translation. Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {
namespace {

bool nameChar(juce::juce_wchar c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

/// The length of the {name} starting at text[i] (both braces), or 0 if none starts there.
int placeholderAt(const juce::String& text, int i) {
    if (text[i] != '{') {
        return 0;
    }
    int j = i + 1;
    while (j < text.length() && nameChar(text[j])) {
        ++j;
    }
    return j > i + 1 && j < text.length() && text[j] == '}' ? j - i + 1 : 0;
}

} // namespace

std::vector<std::string> placeholders(const juce::String& text) {
    std::vector<std::string> names;
    for (int i = 0; i < text.length(); ++i) {
        if (const int n = placeholderAt(text, i); n > 0) {
            names.push_back(text.substring(i + 1, i + n - 1).toStdString());
            i += n - 1;
        }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

const std::vector<ScreenText::Entry>& ScreenText::catalogue() {
    static const std::vector<Entry> entries{
#define AFTERGLOW_MSG_ENTRY(name, id, english) {id, english},
        AFTERGLOW_SCREEN_TEXT(AFTERGLOW_MSG_ENTRY)
#undef AFTERGLOW_MSG_ENTRY
    };
    return entries;
}

ScreenText::ScreenText() {
    for (const auto& e : catalogue()) {
        text_.push_back(
            juce::String::fromUTF8(e.english.data(), static_cast<int>(e.english.size())));
    }
}

ScreenText::ScreenText(const Overrides& overrides) : ScreenText() {
    std::map<std::string_view, std::size_t> index;
    for (std::size_t i = 0; i < catalogue().size(); ++i) {
        index.emplace(catalogue()[i].id, i);
    }
    for (const auto& [id, text] : overrides) {
        const auto at = index.find(id);
        if (at == index.end()) {
            problems_.add(juce::String(id) + ": no such message");
        } else if (text.trim().isEmpty()) { // an entry a translation file left empty
            problems_.add(juce::String(id) + ": empty");
        } else if (placeholders(text) != placeholders(text_[at->second])) {
            problems_.add(juce::String(id) + ": the placeholders must be those of \"" +
                          text_[at->second] + "\"");
        } else {
            text_[at->second] = text;
        }
    }
}

const ScreenText& ScreenText::english() {
    static const ScreenText text;
    return text;
}

juce::String ScreenText::operator()(Msg message, Args args) const {
    const juce::String& text = text_[static_cast<std::size_t>(message)];
    if (args.size() == 0) {
        return text;
    }
    juce::String out;
    int copied = 0;
    for (int i = 0; i < text.length(); ++i) {
        const int n = placeholderAt(text, i);
        if (n == 0) {
            continue;
        }
        const auto name = text.substring(i + 1, i + n - 1).toStdString();
        for (const auto& [key, value] : args) {
            if (key == name) {
                out << text.substring(copied, i) << value;
                copied = i + n;
                break;
            }
        }
        i += n - 1;
    }
    return out + text.substring(copied);
}

} // namespace afterglow::juce_adapter
