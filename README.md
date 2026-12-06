# Afterglow JUCE SDK

Licensing for audio plugins built with JUCE, against [Afterglow](https://afterglow.audio):
serial and account activation, offline licence files, trials, floating seats and update checks.
Every format of your plugin on a computer shares one licence.

The [JUCE SDK guide](https://docs.afterglow.audio/docs/juce-sdk) covers setup, configuration and the
licence screens, and [Licensing in the plugin](https://docs.afterglow.audio/docs/juce-sdk-licensing)
covers how the SDK behaves.

## Add it to your plugin

Each release on the [Releases](https://github.com/miraclesupernova/afterglow-juce/releases) page has
a source archive and its `SHA256SUMS`. With CMake's `FetchContent`, pin the archive by its hash:

```cmake
include(FetchContent)
FetchContent_Declare(afterglow
    URL https://github.com/miraclesupernova/afterglow-juce/releases/download/v0.2.0/afterglow-juce-0.2.0.tar.gz
    URL_HASH SHA256=<the archive's line in SHA256SUMS>)
FetchContent_MakeAvailable(afterglow)

juce_add_module(${afterglow_SOURCE_DIR}/afterglow_juce)
target_link_libraries(afterglow_juce INTERFACE afterglow::platform)
target_link_libraries(MyPlugin PRIVATE afterglow_juce)
```

Or unpack the archive into your repository and use `add_subdirectory` on its folder. Either way,
add JUCE first, as your project already does. When the SDK isn't your top-level project, its
tests and `-Werror` are off.

On Linux, give your `juce_add_plugin` call `NEEDS_CURL TRUE` and install libcurl's development
package: JUCE has no HTTPS there without curl, so the module refuses to build without it.

## What's here

| Path | What |
|---|---|
| `afterglow-core/` | Plain C++17, no JUCE: serials, signed tokens, the licence state machine, the client API calls. |
| `afterglow-platform/` | The licence file, its lock, the machine ID and the licence folder on macOS, Linux and Windows. |
| `afterglow_juce/` | The JUCE module: `LicenseController`, `PluginSession`, `LicenseGate`, `ActivationComponent`. |
| `demo/` | A gain plugin gated by a licence: the worked example. |
| `vectors/` | Test cases the server and the SDK both pass, with the formats they pin down. |
| `third_party/monocypher/` | Ed25519 for token checks, vendored with its licence. |

Requirements: C++17, CMake 3.24 or later, JUCE 7.0.3 or later (7, 8 and 9), on macOS, Linux
(with libcurl) or Windows (built with MSVC for x64 and ARM64). CI builds and tests the oldest and
newest release of each JUCE major version (`cmake/AfterglowJuce.cmake`).

## Build and test

```sh
cmake -S . -B build -DAFTERGLOW_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build
```

The `dev` preset also fetches JUCE 9.0.6 (`-DAFTERGLOW_JUCE_VERSION` picks another) and builds
the module's tests and the demo plugin:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

## Working with a coding agent

[AGENTS.md](AGENTS.md) is for an agent, or a person, working in this repository: its layout, how to
build and test it, and the rules a change must keep. To have an agent add the SDK to your plugin,
paste [docs/AGENTS-snippet.md](docs/AGENTS-snippet.md) into your plugin's own `AGENTS.md`.

## Contributing

This repository is published from Afterglow's own source, and each publish replaces its contents,
so it doesn't take pull requests. Report a bug or ask for a change in an
[issue](https://github.com/miraclesupernova/afterglow-juce/issues), or at
<support@afterglow.audio>.

## Support

Please report bugs and ask questions at <support@afterglow.audio>.

## Licence

MIT. See [LICENSE](LICENSE). Monocypher is under its own licence, in
`third_party/monocypher/LICENCE.md`.
