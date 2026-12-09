/// @file module_icon_windows.cpp
/// Windows: the icon resource of the module the code is in (a plugin's .vst3 or .aaxplugin
/// DLL, an app's .exe). JUCE's resources.rc names it IDI_ICON1, a name rather than a number.
#include "afterglow/platform/module_icon.hpp"
#include "windows_io.hpp"

namespace afterglow::platform {
namespace {

/// Any byte in this module: GetModuleHandleExW names the module that holds it.
const char kIconModuleAnchor = 0;

/// The bytes of one of the module's resources, or none.
std::vector<std::uint8_t> resourceBytes(HMODULE module, LPCWSTR name, LPCWSTR type) {
    const HRSRC found = ::FindResourceW(module, name, type);
    if (found == nullptr) {
        return {};
    }
    const DWORD size = ::SizeofResource(module, found);
    const HGLOBAL loaded = ::LoadResource(module, found);
    if (loaded == nullptr || size == 0) {
        return {};
    }
    const auto* bytes = static_cast<const std::uint8_t*>(::LockResource(loaded));
    if (bytes == nullptr) {
        return {};
    }
    return std::vector<std::uint8_t>(bytes, bytes + size);
}

} // namespace

std::vector<IconImage> ownModuleIcon() {
    try {
        HMODULE module = nullptr;
        if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                      GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  reinterpret_cast<LPCWSTR>(&kIconModuleAnchor), &module)) {
            return {};
        }
        // The types by number (RT_GROUP_ICON is 14, RT_ICON 3): the RT_ macros follow UNICODE.
        const auto group = resourceBytes(module, L"IDI_ICON1", MAKEINTRESOURCEW(14));
        std::vector<IconImage> out;
        for (const auto& entry : iconGroupEntries(group.data(), group.size())) {
            auto bytes = resourceBytes(module, MAKEINTRESOURCEW(entry.id), MAKEINTRESOURCEW(3));
            if (!bytes.empty()) {
                out.push_back({entry.size, std::move(bytes)});
            }
        }
        return out;
    } catch (...) {
        return {}; // out of memory, say: no icon, never a failure
    }
}

} // namespace afterglow::platform
