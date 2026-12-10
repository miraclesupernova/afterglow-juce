/// @file version.hpp
/// The SDK's own version, for diagnostics. A test holds it to the module declaration in
/// afterglow_juce.h and the project version in CMakeLists.txt.
#pragma once
#include <string_view>

namespace afterglow {
/// This SDK's version, as released.
constexpr std::string_view kSdkVersion = "0.10.3";
} // namespace afterglow
