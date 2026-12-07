// View's own logic, beyond its fields: what the screens may do with what the build gave.
// Included by afterglow_juce.cpp.

namespace afterglow::juce_adapter {

std::string View::buyLink() const {
    // https only: the link opens in the browser, and any other scheme could open something
    // else on the computer. No spaces or control characters, and a host after the scheme.
    constexpr std::string_view kScheme = "https://";
    if (buyUrl.size() <= kScheme.size()) {
        return {};
    }
    for (std::size_t i = 0; i < buyUrl.size(); ++i) {
        const auto c = static_cast<unsigned char>(buyUrl[i]);
        const auto lower = static_cast<char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
        if (c <= 0x20 || c >= 0x7F || (i < kScheme.size() && lower != kScheme[i])) {
            return {};
        }
    }
    return buyUrl[kScheme.size()] == '/' ? std::string() : buyUrl;
}

} // namespace afterglow::juce_adapter
