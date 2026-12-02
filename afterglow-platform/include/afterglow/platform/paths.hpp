/// @file paths.hpp
/// Where a product's licence file lives: one folder per account and product,
/// shared by every format and process on the machine.
///
/// - macOS: ~/Library/Application Support/Afterglow/<account>/<product>/
/// - Linux: ~/.local/share/Afterglow/<account>/<product>/
///
/// The home folder comes from the password database, never $HOME: in a sandbox $HOME points
/// into the container (as Logic's sandboxed AU host does), and one format would then
/// keep a licence file no other format sees. $XDG_DATA_HOME is ignored for the same reason:
/// Flatpak and Snap point it into the app's folder.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace afterglow::platform {

/// The user's home folder from the password database (getpwuid_r), or nothing.
std::optional<std::string> realHome();

/// The licence folder for an account's product. Nothing when the home folder is unknown or
/// an ID is not an Afterglow ID ("acc_"/"prd_" and lowercase letters and digits), which also
/// keeps the IDs from naming a path outside it.
std::optional<std::string> licenseDirectory(std::string_view accountId, std::string_view productId);

/// The licence file and its lock file inside a licence folder.
std::string licenseFile(const std::string& directory);
std::string lockFile(const std::string& directory);

} // namespace afterglow::platform
