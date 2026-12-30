/// @file build_key.hpp
/// The key of these tests' build, for every test program that shares test_main.cpp.
#pragma once

#include <string>

namespace afterglow::test {

/// The publishable key of these tests' pluginConfig(); empty but for the test that sets it.
std::string& buildKey();

} // namespace afterglow::test
