/// @file io.hpp
/// What each system's adapters provide to the shared code (paths.cpp). Internal.
#pragma once

#include <optional>
#include <string>

namespace afterglow::platform::detail {

/// The separator the system's own paths use.
#if defined(_WIN32)
constexpr char kSeparator = '\\';
#else
constexpr char kSeparator = '/';
#endif

/// Creates directory and any missing parents, private to the user (mode 0700 on POSIX;
/// on Windows the per-user ACL they inherit), leaving existing ones as they are. Returns
/// false if it does not exist afterwards.
bool makeDirectories(const std::string& directory);

/// The per-user folder that holds the Afterglow folder, or nothing when it is unknown.
std::optional<std::string> dataRoot();

} // namespace afterglow::platform::detail
