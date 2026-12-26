# afterglow-core

The JUCE module compiles this folder in `../afterglow_juce_core.cpp`. CMake also builds it as the `afterglow::core` library, for its tests and for projects without JUCE.

Pure C++17 licensing core with no JUCE dependency: serial parsing, token verification (`token.hpp`, which checks tokens exactly as the server signs them, with vendored Monocypher), the device fingerprint (`fingerprint.hpp`), offline files (`offline_file.hpp`), the licence file's contents (`license_cache.hpp`), the licence state machine and session latches, the clock rollback guard, the client API calls (`api_client.hpp`), the call schedule (`schedule.hpp`), what a licence unlocks (`coverage.hpp`: entitlements and release coverage, answers for the plugin to act on), content only a licence opens (`content.hpp`), an update's installer and its check (`download.hpp`, with `sha256.hpp`), `Licensing` (`licensing.hpp`, which joins them with the licence file, and `outcome.hpp`, what its calls answer), and the ports (`Transport`, `Storage`, `Clock`, `Fingerprint`, `Lock`, `Entropy`) that hosts implement.

## Without JUCE

A plugin on another framework (iPlug2, DPF, plain CMake), or any C++17 program, uses this folder through the SDK's own `CMakeLists.txt`:

```cmake
include(FetchContent)
FetchContent_Declare(afterglow
    URL https://github.com/miraclesupernova/afterglow-juce/releases/download/v<version>/afterglow-juce-<version>.tar.gz
    URL_HASH SHA256=<the archive's line in SHA256SUMS>)
FetchContent_MakeAvailable(afterglow)

target_link_libraries(MyPlugin PRIVATE afterglow::platform)
```

- `afterglow::platform` is `afterglow::core` and every port but one, on macOS, Linux and Windows: the licence file and its lock, the machine ID, the clock and random bytes (`../platform/README.md`). Link `afterglow::core` alone to implement all six yourself.
- **The transport is yours:** implement `Transport` (`ports.hpp`, which lists what it must do) over your framework's HTTP client.
- **The thread is yours:** one `Licensing` per plugin binary, called from one background thread. `load()`, then `tick()` whenever `nextTickUnix()` passes and at least every minute; never in a constructor, since hosts construct plugins while they scan. Pass every call the same monotonic clock.
- **The audio thread** reads the `Snapshot` your worker publishes through atomics, and keeps a `Session` per plugin instance (`license_state.hpp`): `startSession()`, then `refreshSession()` each block. They are pure and real-time safe, and never cut an instance that is playing. Fade what `sessionAudioEnabled()` turns on or off.
- **The screens are yours.** The licence window, its words and the feedback form are the JUCE module's.
- Never link these libraries into a plugin that has the `afterglow_juce` module: it compiles the same sources, and the linker would find each twice.

`example/` is a console program that does all of it but the connection. The test `afterglow_core_without_juce` configures, builds and runs it as a project of its own.

## Working on it

- **Build and test:** `cmake --preset dev && cmake --build --preset dev && ctest --preset dev` (Catch2 tests in `tests/`). `tests/fake_api.hpp` models the client API and signs real tokens.
- **Rules:** no exceptions or allocation on the audio thread; `sessionAudioEnabled()`, `startSession()` and `refreshSession()` are pure, `noexcept` and allocation-free, and take time as an argument (no clock reads). Test vectors shared with Afterglow's server live in `../vectors/`.
