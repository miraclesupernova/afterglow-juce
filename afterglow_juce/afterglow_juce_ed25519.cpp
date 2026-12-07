// Monocypher's optional SHA-512 Ed25519 (RFC 8032, as the server signs), vendored as upstream
// ships it: see afterglow_juce_monocypher.cpp.
// The order is the point: clang-format must not sort these.
// clang-format off
#include "third_party/vendored_begin.h"
#include "third_party/monocypher/monocypher-ed25519.c"
#include "third_party/vendored_end.h"
// clang-format on
