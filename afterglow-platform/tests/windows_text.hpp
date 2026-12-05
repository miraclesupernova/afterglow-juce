// <windows.h> and UTF-8 to UTF-16 for the Windows tests (the SDK's own are internal).
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <windows.h>

inline std::wstring widen(const std::string& utf8) {
    const int inLen = static_cast<int>(utf8.size());
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), inLen, nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) {
        ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), inLen, out.data(), n);
    }
    return out;
}

inline std::string narrow(const std::wstring& utf16) {
    const int inLen = static_cast<int>(utf16.size());
    const int n =
        ::WideCharToMultiByte(CP_UTF8, 0, utf16.data(), inLen, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) {
        ::WideCharToMultiByte(CP_UTF8, 0, utf16.data(), inLen, out.data(), n, nullptr, nullptr);
    }
    return out;
}

/// An environment variable, or empty when it is not set.
inline std::wstring getEnv(const wchar_t* name) {
    const DWORD n = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) {
        return {};
    }
    std::wstring out(n, L'\0');
    const DWORD got = ::GetEnvironmentVariableW(name, out.data(), n);
    out.resize(got < n ? got : 0); // got excludes the terminator
    return out;
}
