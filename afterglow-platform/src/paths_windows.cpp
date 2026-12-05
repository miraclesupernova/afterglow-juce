/// @file paths_windows.cpp
/// The home folder and the data root on Windows, from the user's account, never the process's
/// environment.
///
/// A host can start its plugins with any environment, and %USERPROFILE% or %LOCALAPPDATA% set
/// there would give one format a licence file no other format sees (as $HOME does in a macOS
/// sandbox). The shell stores the local app data folder as "%USERPROFILE%\AppData\Local"
/// (REG_EXPAND_SZ), and SHGetKnownFolderPath does not document which environment it expands
/// that with. So the value is read unexpanded and expanded with ExpandEnvironmentStringsForUser,
/// documented to use "the environment block established for the specified user": the one
/// CreateEnvironmentBlock builds from the user's profile and registry, not this process's. The
/// home folder is GetUserProfileDirectory, documented to return "the root directory of the
/// specified user's profile" from the user's token.
#include "afterglow/platform/paths.hpp"
#include "io.hpp"
#include "windows_io.hpp"

#include <userenv.h>
#include <vector>

namespace afterglow::platform {
namespace {

/// This process's token, with the access ExpandEnvironmentStringsForUser documents it needs.
class ProcessToken {
  public:
    ProcessToken() {
        if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY | TOKEN_IMPERSONATE, &h_) == 0) {
            h_ = nullptr;
        }
    }
    ~ProcessToken() {
        if (h_ != nullptr) {
            ::CloseHandle(h_);
        }
    }
    ProcessToken(const ProcessToken&) = delete;
    ProcessToken& operator=(const ProcessToken&) = delete;
    HANDLE get() const { return h_; }

  private:
    HANDLE h_ = nullptr;
};

/// An absolute path: a drive's ("C:\...") or a share's ("\\server\...").
bool absolute(const std::wstring& path) {
    return (path.size() >= 3 && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) ||
           (path.size() >= 3 && path[0] == L'\\' && path[1] == L'\\');
}

std::optional<std::string> profileDirectory(HANDLE token) {
    std::vector<wchar_t> buf(32768);
    DWORD size = static_cast<DWORD>(buf.size());
    if (token == nullptr || ::GetUserProfileDirectoryW(token, buf.data(), &size) == 0 ||
        !absolute(buf.data())) {
        return std::nullopt;
    }
    return detail::narrow(buf.data());
}

/// The local app data folder as the shell records it for this user, unexpanded (folder
/// redirection writes it here too), or nothing.
std::optional<std::wstring> localAppDataUnexpanded() {
    const wchar_t* key =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\User Shell Folders";
    // RRF_NOEXPAND: the raw string, %USERPROFILE% and all (RRF_RT_REG_EXPAND_SZ requires it).
    const DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND;
    DWORD bytes = 0;
    if (::RegGetValueW(HKEY_CURRENT_USER, key, L"Local AppData", flags, nullptr, nullptr, &bytes) !=
            ERROR_SUCCESS ||
        bytes < sizeof(wchar_t)) {
        return std::nullopt;
    }
    std::vector<wchar_t> buf(bytes / sizeof(wchar_t) + 1, L'\0');
    bytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
    if (::RegGetValueW(HKEY_CURRENT_USER, key, L"Local AppData", flags, nullptr, buf.data(),
                       &bytes) != ERROR_SUCCESS ||
        buf[0] == L'\0') {
        return std::nullopt;
    }
    return std::wstring(buf.data());
}

} // namespace

std::optional<std::string> realHome() {
    const ProcessToken token;
    return profileDirectory(token.get());
}

std::optional<std::string> detail::dataRoot() {
    // Local, not roaming (AppData\Roaming): the licence file holds a token for this computer's
    // ID, so a roaming profile must not carry it to another computer.
    const ProcessToken token;
    if (token.get() == nullptr) {
        return std::nullopt;
    }
    if (const auto raw = localAppDataUnexpanded()) {
        std::vector<wchar_t> buf(32768);
        if (::ExpandEnvironmentStringsForUserW(token.get(), raw->c_str(), buf.data(),
                                               static_cast<DWORD>(buf.size())) != 0 &&
            absolute(buf.data())) {
            return narrow(buf.data());
        }
        return std::nullopt; // recorded but unusable: not some other folder instead
    }
    // Not recorded (a profile the shell has not set up): the documented default location.
    const auto home = profileDirectory(token.get());
    return home ? std::optional<std::string>(*home + "\\AppData\\Local") : std::nullopt;
}

} // namespace afterglow::platform
