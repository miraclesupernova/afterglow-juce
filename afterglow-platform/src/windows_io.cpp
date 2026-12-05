/// @file windows_io.cpp
/// UTF-8 and UTF-16, and folder creation for the licence folder, on Windows.
#include "windows_io.hpp"

#include "io.hpp"

#include <climits>

namespace afterglow::platform::detail {

std::optional<std::wstring> widen(const std::string& utf8) {
    if (utf8.empty()) {
        return std::wstring();
    }
    if (utf8.size() > static_cast<std::size_t>(INT_MAX) || utf8.find('\0') != std::string::npos) {
        return std::nullopt;
    }
    const int inLen = static_cast<int>(utf8.size());
    const int n =
        ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), inLen, nullptr, 0);
    if (n <= 0) {
        return std::nullopt;
    }
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), inLen, out.data(), n) !=
        n) {
        return std::nullopt;
    }
    return out;
}

std::optional<std::string> narrow(const wchar_t* utf16) {
    if (utf16 == nullptr) {
        return std::nullopt;
    }
    if (utf16[0] == L'\0') {
        return std::string();
    }
    // -1: the input is NUL-terminated, and the counts below include the terminator.
    const int n = ::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, utf16, -1, nullptr, 0,
                                        nullptr, nullptr);
    if (n <= 1) {
        return std::nullopt;
    }
    std::string out(static_cast<std::size_t>(n), '\0');
    if (::WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, utf16, -1, out.data(), n, nullptr,
                              nullptr) != n) {
        return std::nullopt;
    }
    out.pop_back(); // the terminator
    return out;
}

bool isDirectory(const std::wstring& path) {
    const DWORD attributes = ::GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool makeDirectories(const std::string& directory) {
    const auto wide = widen(directory);
    if (!wide || wide->empty()) {
        return false;
    }
    // Each CreateDirectoryW's own answer is ignored, as on POSIX: a drive root or an existing
    // folder answers with an error, and a real failure shows below as a missing folder. New
    // folders take the ACL of the folder they are made in (null security attributes), which
    // under the local app data folder is the user's, SYSTEM's and the administrators'.
    for (std::size_t at = 1; at <= wide->size(); ++at) {
        if (at == wide->size() || (*wide)[at] == L'\\' || (*wide)[at] == L'/') {
            ::CreateDirectoryW(wide->substr(0, at).c_str(), nullptr);
        }
    }
    return isDirectory(*wide);
}

} // namespace afterglow::platform::detail
