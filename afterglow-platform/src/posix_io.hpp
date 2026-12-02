/// @file posix_io.hpp
/// Small POSIX helpers shared by the storage and lock adapters. Internal.
#pragma once

#include <string>

namespace afterglow::platform::detail {

/// Creates directory and any missing parents with mode 0700 (existing ones are left as they
/// are). Returns false if it does not exist afterwards.
bool makeDirectories(const std::string& directory);

} // namespace afterglow::platform::detail
