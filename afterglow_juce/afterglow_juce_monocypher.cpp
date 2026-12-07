// Monocypher, vendored as upstream ships it (third_party/README.md), compiled as C++: its
// header gives the functions C linkage, and their afterglow_crypto_ prefix keeps them apart from
// any other copy in the plugin. Its optional SHA-512 Ed25519 is afterglow_juce_ed25519.cpp:
// upstream builds the two as separate compile units, and each defines the same helper macros.
// The order is the point: clang-format must not sort these.
// clang-format off
#include "third_party/vendored_begin.h"
#include "third_party/monocypher/monocypher.c"
#include "third_party/vendored_end.h"
// clang-format on
