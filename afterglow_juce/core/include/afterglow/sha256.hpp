/// @file sha256.hpp
/// SHA-256 (FIPS 180-4), fed in pieces: the plugin hashes an installer as it arrives and
/// compares the digest with the one the server published for it.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace afterglow {

/// A running SHA-256.
class Sha256 {
  public:
    Sha256() noexcept;
    /// Adds size bytes at data.
    void update(const std::uint8_t* data, std::size_t size) noexcept;
    /// Adds text's bytes.
    void update(std::string_view text) noexcept;
    /// The digest of everything added. The object is spent afterwards: start a new one.
    std::array<std::uint8_t, 32> finish() noexcept;
    /// finish(), as 64 lowercase hex characters.
    std::string finishHex();

  private:
    void block(const std::uint8_t* p) noexcept;
    std::array<std::uint32_t, 8> h_;
    std::array<std::uint8_t, 64> buffer_{};
    std::size_t used_ = 0;
    std::uint64_t bytes_ = 0;
};

} // namespace afterglow
