# afterglow-core

The module compiles this folder in `../afterglow_juce_core.cpp`; CMake also builds it as the `afterglow::core` library for its tests.

Pure C++17 licensing core with no JUCE dependency: serial parsing, token verification (`token.hpp`, which checks tokens exactly as the server signs them, with vendored Monocypher), the device fingerprint (`fingerprint.hpp`), offline files (`offline_file.hpp`), the licence file's contents (`license_cache.hpp`), the licence state machine and session latches, the clock rollback guard, the client API calls (`api_client.hpp`), the call schedule (`schedule.hpp`), what a licence unlocks (`coverage.hpp`: entitlements and release coverage, answers for the plugin to act on), an update's installer and its check (`download.hpp`, with `sha256.hpp`), `Licensing` (`licensing.hpp`, which joins them with the licence file), and the ports (`Transport`, `Storage`, `Clock`, `Fingerprint`, `Lock`, `Entropy`) that hosts implement.

- **Build and test:** `cmake --preset dev && cmake --build --preset dev && ctest --preset dev` (Catch2 tests in `tests/`). `tests/fake_api.hpp` models the client API and signs real tokens.
- **Rules:** no exceptions or allocation on the audio thread; `sessionAudioEnabled()`, `startSession()` and `refreshSession()` are pure, `noexcept` and allocation-free, and take time as an argument (no clock reads). Test vectors shared with Afterglow's server live in `../vectors/`.
