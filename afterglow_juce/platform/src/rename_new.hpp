/// @file rename_new.hpp
/// renameNew()'s fallbacks on macOS and Linux, for a file system without a rename that refuses
/// to replace: declared here so the tests run them on any file system. Internal.
#pragma once

#include "afterglow/platform/new_file.hpp"

#include <string>

namespace afterglow::platform::detail {

/// Links to to from's file, then unlinks from: link() refuses a name anything holds. Failed
/// with errno set when the file system has no hard links.
Claim renameByLink(const std::string& from, const std::string& to);

/// Looks at to, then renames when nothing is there: the last resort, with a moment between
/// the look and the rename in which another program could take the name.
Claim renameIfFree(const std::string& from, const std::string& to);

} // namespace afterglow::platform::detail
