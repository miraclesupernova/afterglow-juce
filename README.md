# Afterglow JUCE SDK

Licensing for audio plugins built with JUCE, against [Afterglow](https://afterglow.audio):
serial and account activation, offline licence files, trials, floating seats and update checks.
Every format of your plugin on a computer shares one licence.

The [JUCE SDK guide](https://docs.afterglow.audio/docs/juce-sdk) covers setup, configuration and the
licence screens, and [Licensing in the plugin](https://docs.afterglow.audio/docs/juce-sdk-licensing)
covers how the SDK behaves.

| Activating a computer | On a floating seat |
|---|---|
| ![The licence window before activation: enter a serial, sign in, start the free trial, or work offline](docs/licence-activate.png) | ![The licence window on a floating seat: give it back, borrow it for 7 days, or remove it from this computer](docs/licence-floating.png) |

The licence window that comes with the SDK, in two of the
[demo plugins](https://github.com/miraclesupernova/afterglow-demos), each with its own colours.

## Add it to your plugin

The SDK is one JUCE module, the `afterglow_juce` folder, which compiles everything it needs. Add it
as you would any module, after JUCE.

Each release on the [Releases](https://github.com/miraclesupernova/afterglow-juce/releases) page has
a source archive and its `SHA256SUMS`. With CMake's `FetchContent`, pin the archive by its hash:

```cmake
include(FetchContent)
FetchContent_Declare(afterglow
    URL https://github.com/miraclesupernova/afterglow-juce/releases/download/v1.0.0/afterglow-juce-1.0.0.tar.gz
    URL_HASH SHA256=<the archive's line in SHA256SUMS>)
FetchContent_MakeAvailable(afterglow)

juce_add_module(${afterglow_SOURCE_DIR}/afterglow_juce)
target_link_libraries(MyPlugin PRIVATE afterglow_juce)
```

Or copy the `afterglow_juce` folder into your repository and give `juce_add_module` its path. In
Projucer, add it under **Modules** with **Add a module from a specified folder**;
`demo/AfterglowDemo.jucer` is a worked example.

On Linux, give your `juce_add_plugin` call `NEEDS_CURL TRUE` (in Projucer, leave `juce_core`'s
`JUCE_USE_CURL` on) and install libcurl's development package: JUCE has no HTTPS there without
curl, so the module refuses to build without it.

### Without JUCE

The licensing itself is plain C++17. In a project on another framework, `FetchContent_MakeAvailable`
as above, then link `afterglow::platform` instead of adding the module, and bring your own HTTP
client, background thread and screens.
[`afterglow_juce/core/README.md`](afterglow_juce/core/README.md) says how, and
`afterglow_juce/core/example/` is a small program that does it.

## What's here

| Path | What |
|---|---|
| `afterglow_juce/` | The JUCE module, and the whole SDK: `LicenseController`, `PluginSession`, `LicenseGate`, `ActivationComponent`, and `PluginFeedback`, a form for bug reports and ideas. |
| `afterglow_juce/core/` | Plain C++17, no JUCE: serials, signed tokens, the licence state machine, the client API calls. Usable on its own: see [Without JUCE](#without-juce). |
| `afterglow_juce/platform/` | The licence file, its lock, the machine ID and the licence folder on macOS, Linux and Windows. |
| `afterglow_juce/third_party/monocypher/` | Ed25519 for token checks, vendored with its licence. |
| `demo/` | A gain plugin gated by a licence: the worked example, for CMake and for Projucer. |
| `vectors/` | Test cases the server and the SDK both pass, with the formats they pin down. |

Requirements: C++17, CMake 3.24 or later or Projucer, JUCE 7.0.3 or later (7, 8 and 9), on macOS, Linux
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

MIT. See [LICENSE](LICENSE). Two others' works are compiled into a plugin with it, each under its
own licence: the icons of the licence window, from Lucide
(`afterglow_juce/third_party/lucide/LICENSE`, ISC), and Monocypher
(`afterglow_juce/third_party/monocypher/LICENCE.md`, BSD-2-Clause or CC0-1.0).
[The notices to ship](https://docs.afterglow.audio/docs/juce-sdk#licence-notices) says what goes
with your plugin.
