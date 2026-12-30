/// @file desktop.hpp
/// Opening a page or a folder with the desktop's own program, on Linux.
///
/// JUCE does this through "/bin/sh -c", with the address inside double quotes, where a shell
/// still runs $(...) and `...`: an address from a server, or a folder's name, could run a
/// command. Here no shell reads it: the program gets it as one argument, as it stands.
#pragma once

#include <string>

namespace afterglow::platform {

#if !defined(_WIN32) && !defined(__APPLE__)
/// Opens target, a page's address or a folder's path, with xdg-open, or with a browser where
/// that isn't installed. False when there is neither, target is empty or starts with "-" (an
/// option, not an address), or no process can be made. Whether the page then opens is not
/// known. Doesn't wait for the program, which gets none of this process's files and is never
/// this process's child: a host has nothing to collect when it ends.
bool openWithDesktop(const std::string& target);
#endif

} // namespace afterglow::platform
