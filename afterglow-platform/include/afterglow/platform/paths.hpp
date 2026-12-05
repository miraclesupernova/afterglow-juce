/// @file paths.hpp
/// Where a product's licence file lives: one folder per account and product,
/// shared by every format and process on the machine.
///
/// - macOS: ~/Library/Application Support/Afterglow/<account>/<product>/
/// - Linux: ~/.local/share/Afterglow/<account>/<product>/
/// - Windows: %LOCALAPPDATA%\Afterglow\<account>\<product>\ (the user's local app data folder
///   as the shell records it, expanded with the user's environment, never this process's)
///
/// The home folder comes from the password database, never $HOME: in a sandbox $HOME points
/// into the container (as Logic's sandboxed AU host does), and one format would then
/// keep a licence file no other format sees. $XDG_DATA_HOME is ignored for the same reason:
/// Flatpak and Snap point it into the app's folder. On Windows the user's account
/// stands in for the password database, and the environment is ignored likewise.
///
/// Windows uses the local, not the roaming, app data folder: like Application Support on
/// macOS it is per user, and a licence is bound to this computer's ID, so it must not follow
/// a roaming profile to another computer.
///
/// Paths are UTF-8 on every system, with the system's own separator.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace afterglow::platform {

/// The user's home folder, or nothing: from the password database (getpwuid_r) on macOS and
/// Linux, GetUserProfileDirectory on Windows.
std::optional<std::string> realHome();

/// The licence folder for an account's product. Nothing when the data folder is unknown or
/// an ID is not an Afterglow ID ("acc_"/"prd_" and lowercase letters and digits), which also
/// keeps the IDs from naming a path outside it.
std::optional<std::string> licenseDirectory(std::string_view accountId, std::string_view productId);

/// The licence file and its lock file inside a licence folder.
std::string licenseFile(const std::string& directory);
std::string lockFile(const std::string& directory);

/// Creates a licence folder and its missing parents as FileStorage does, private to the user
/// (0700 on macOS and Linux; on Windows the per-user ACL of the folder it is made in).
/// Returns false if it does not exist afterwards.
bool makeLicenseDirectory(const std::string& directory);

} // namespace afterglow::platform
