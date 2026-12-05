/// @file windows_io.hpp
/// <windows.h> and UTF-8 to UTF-16 conversion for the Windows adapters. Internal.
///
/// Every path the adapters take is UTF-8 and every Win32 call they make is the wide (W)
/// one: the ANSI (A) calls read paths in the user's code page, which cannot name every
/// folder (a user name in another script, say).
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <optional>
#include <string>
#include <windows.h>

namespace afterglow::platform::detail {

/// UTF-8 to UTF-16, or nothing for invalid UTF-8 or an embedded NUL.
std::optional<std::wstring> widen(const std::string& utf8);

/// UTF-16 to UTF-8, or nothing for unpaired surrogates.
std::optional<std::string> narrow(const wchar_t* utf16);

/// Whether path names a folder. GetFileAttributesW reads the entry itself and does not follow
/// a reparse point, so a junction or a symlink to a folder counts as one too.
bool isDirectory(const std::wstring& path);

} // namespace afterglow::platform::detail
