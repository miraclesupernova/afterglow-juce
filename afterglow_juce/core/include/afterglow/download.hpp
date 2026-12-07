/// @file download.hpp
/// An update's installer, downloaded by the plugin itself: the link the server gives a
/// device holding a seat, the name the file is saved under, and the check that the bytes are
/// the ones the server published. The fetch and the file are the adapter's; the plugin never
/// runs what it downloaded.
#pragma once

#include "afterglow/sha256.hpp"
#include "afterglow/updates.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace afterglow {

/// The server's answer to a download link request.
struct DownloadLink {
    enum class Kind {
        Ready,       ///< url fetches installer, with no credentials.
        Refused,     ///< 4xx: errorCode says why (NO_SEAT, RELEASE_NOT_COVERED...).
        Unreachable, ///< No usable answer: try again later, or use the portal.
    };
    Kind kind = Kind::Unreachable;
    int status = 0;        ///< The HTTP status, for logs.
    std::string url;       ///< When Ready: https only.
    Installer installer;   ///< When Ready: what the bytes must be.
    std::string errorCode; ///< When Refused.
};

/// The largest installer the plugin downloads: 8 GiB.
constexpr std::uint64_t kMaxInstallerBytes = std::uint64_t{8} * 1024 * 1024 * 1024;

/// Whether installer is one the plugin may fetch: an "art_" ID, a size from 1 byte to
/// kMaxInstallerBytes, a 64-character lowercase hex SHA-256, and a name that
/// installerFileName() keeps something of.
bool installerShaped(const Installer& installer);

/// The chip this plugin was built for, as the API names it ("arm64", "x64"), which is what
/// its host runs; empty for any other.
std::string_view buildArch() noexcept;

/// name made safe to save in the Downloads folder: its last path part, without characters
/// macOS or Windows refuse or that would hide the file, without a leading "~" (a home folder
/// to path code), at most 120 bytes of UTF-8. Empty when nothing usable is left ("..", "",
/// only separators).
std::string installerFileName(std::string_view name);

/// The name to try when name is taken: "Meridian 1.4.0 (2).pkg" for n = 2, the number before
/// the extension. n < 2 gives name.
std::string numberedFileName(std::string_view name, int n);

/// The check of an installer's bytes as they arrive: never more than its size, and, at the
/// end, exactly its size and SHA-256.
class InstallerCheck {
  public:
    explicit InstallerCheck(Installer installer);
    /// Adds a piece. False once the bytes exceed the installer's size: stop and discard.
    bool add(const std::uint8_t* data, std::size_t size);
    /// Bytes added so far.
    std::uint64_t received() const noexcept { return received_; }
    /// received() of the size, 0 to 1.
    double fraction() const noexcept;
    /// Whether everything added is the installer: its size and its SHA-256. Spends the hash.
    bool matches();
    /// The installer being checked.
    const Installer& installer() const noexcept { return installer_; }

  private:
    Installer installer_;
    Sha256 hash_;
    std::uint64_t received_ = 0;
    bool over_ = false;
};

} // namespace afterglow
