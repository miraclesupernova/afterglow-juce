# Monocypher 4.0.3 with its optional SHA-512 Ed25519 (RFC 8032 Ed25519, as the
# server signs), vendored with the crypto_ prefix renamed afterglow_crypto_ (see
# ../README.md). Built as C with hidden visibility so neither its symbols nor ours can
# collide with another copy linked into the same plugin or loaded into the same host.
add_library(afterglow_monocypher STATIC monocypher.c monocypher-ed25519.c)
add_library(afterglow::monocypher ALIAS afterglow_monocypher)
target_include_directories(afterglow_monocypher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# The header alone (the test fakes sign tokens; in the module's tests the module compiles it).
add_library(afterglow_monocypher_headers INTERFACE)
add_library(afterglow::monocypher_headers ALIAS afterglow_monocypher_headers)
target_include_directories(afterglow_monocypher_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(afterglow_monocypher PROPERTIES
    C_STANDARD 99
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden)
