/// @file machine_id_windows.cpp
/// Windows machine ID: MachineGuid, which Windows Setup writes once per installation.
#include "afterglow/fingerprint.hpp"
#include "afterglow/platform/machine_id.hpp"
#include "windows_io.hpp"

namespace afterglow::platform {

std::string_view PlatformFingerprint::platformName() const {
    return afterglow::platform::kWindows;
}

std::optional<std::string> PlatformFingerprint::machineId() const {
    // KEY_WOW64_64KEY: a 32-bit host on 64-bit Windows would otherwise read the WOW6432Node
    // view, which has no MachineGuid (or, if something wrote one there, a different one), and
    // its plugins would be another device than the same plugins in a 64-bit host.
    HKEY key = nullptr;
    if (::RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0,
                        KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    // A GUID is 36 characters, 38 with braces; the room to spare is for a value someone
    // changed by hand, which the fingerprint then judges. RRF_RT_REG_SZ refuses any other
    // type and guarantees the terminator.
    wchar_t value[128] = {};
    DWORD bytes = static_cast<DWORD>(sizeof value);
    const LSTATUS status =
        ::RegGetValueW(key, nullptr, L"MachineGuid", RRF_RT_REG_SZ, nullptr, value, &bytes);
    ::RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        return std::nullopt;
    }
    // The raw value: afterglow::deviceId() trims it, drops braces and upper-cases it.
    auto out = detail::narrow(value);
    if (out && out->empty()) {
        out.reset();
    }
    return out;
}

} // namespace afterglow::platform
