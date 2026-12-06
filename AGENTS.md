# Working in the Afterglow JUCE SDK

For anyone, person or coding agent, who reads, builds, tests or forks this SDK. To add the SDK to a
plugin instead, read the [JUCE SDK guide](https://docs.afterglow.audio/docs/juce-sdk), and paste
[docs/AGENTS-snippet.md](docs/AGENTS-snippet.md) into your plugin's own `AGENTS.md`.

## Layout

| Path | What | May use |
|---|---|---|
| `afterglow-core/` | The licensing logic: serials, signed tokens, the licence state machine, the call schedule, the clock guard, offline files, the client API calls. Tests in `afterglow-core/tests/`. | The C++17 standard library and Monocypher. No JUCE, no IO. |
| `afterglow-platform/` | The core's ports on macOS, Linux and Windows: the licence file and its lock, the machine ID, the clock, random bytes, the licence folder. Tests in `afterglow-platform/tests/`. | The core and the operating system. No JUCE. |
| `afterglow_juce/` | The JUCE module: `LicenseController`, `PluginSession`, `LicenseGate`, `ActivationComponent`, `JuceTransport`. Tests in `afterglow_juce/tests/`. | The core, the platform library and JUCE. |
| `demo/` | A gain plugin gated by a licence: the worked example of the module. | The module, as a plugin would. |
| `vectors/` | Test cases the licence server and this SDK both pass. `vectors/README.md` states each format's rules. | Read by the core's tests. |
| `third_party/monocypher/` | Ed25519, vendored with its own licence. | Nothing else here. |

Each folder has a README with more detail.

## Build and test

These are the commands this repository's CI runs. You need CMake 3.24 or later and a C++17
compiler.

The core and platform libraries and their tests, without JUCE:

```sh
cmake -S . -B build -DAFTERGLOW_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 4 --config Debug
ctest --test-dir build --output-on-failure -C Debug
```

Everything, with the JUCE module's tests and the demo plugin. The `dev` preset fetches JUCE 9.0.6
and clap-juce-extensions; `-DAFTERGLOW_JUCE_VERSION` picks another JUCE release from
`cmake/AfterglowJuce.cmake`, as CI does for each one:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev
```

On Linux, install JUCE's dependencies and libcurl's development package first (the list is in
`.github/workflows/ci.yml`), and run the module's tests under a display server, such as
`xvfb-run -a ctest --preset dev`. On Windows, the Visual Studio generator builds every
configuration in one folder, so name it: `--config Debug` and `-C Debug`.

The `[real-api]` test case in `afterglow_juce/tests/` runs against a live API only when its
variables are set (see `afterglow_juce/README.md`), and is skipped otherwise. Use a test-mode
account and key for it, never a live one.

## Rules a change must keep

- **The core has no IO.** No files, network, clock, threads or randomness in `afterglow-core`: it
  reaches them through its ports (`Transport`, `Storage`, `Clock`, `Fingerprint`, `Lock`, `Entropy`),
  which `afterglow-platform` and the module implement. Decisions are pure functions that take the
  time as an argument, so a test can drive any moment without a real clock.
- **Never block the audio thread.** `PluginSession::transportPlaying()`,
  `PluginSession::audioEnabled()` and `LicenseGate::process()` run on it: they must not lock,
  allocate, throw or do IO. Nothing else runs there.
- **Never work in a constructor.** Hosts construct plugins while they scan. A constructor makes no
  network call, reads no file and opens no window; licensing starts in `PluginSession::prepare()`,
  from `prepareToPlay`.
- **Network calls and file IO stay on the controller's worker thread.** The message thread queues
  commands and reads a `View`; it never waits on the network.
- **Never edit the files in `vectors/` by hand.** The licence server's tests generate them, and
  both sides must agree byte for byte. If a vector looks wrong, open an issue.
- **Tokens: an unknown claim is ignored unless the token's `crit` lists it.** A claim listed in
  `crit` that this SDK doesn't know makes it refuse the token, because that claim limits what the
  licence allows. Never accept such a token, and never refuse one for a claim that only adds
  information.
- **Format with clang-format**, using the `.clang-format` at the root: `clang-format -i` on every
  C++ file you change.
- **Every change comes with a test** in the matching `tests/` folder, and the build stays free of
  warnings: it treats them as errors when the SDK is the top-level project.
- **Keep the symbols hidden.** The core and platform libraries build with hidden visibility, so two
  plugins on different SDK versions can load in one host. Don't export anything new.

## Changes: issues, not pull requests

This repository is published from Afterglow's own source, and each publish replaces its contents,
so a pull request here can't be merged. Report a bug or ask for a change in an
[issue](https://github.com/miraclesupernova/afterglow-juce/issues), or write to
<support@afterglow.audio>. Include the SDK version, the system and host, and the steps to
reproduce it.

You may fork the SDK under its MIT licence. A fork that changes the token, serial, offline file or
device ID rules stops agreeing with the licence server, so keep those as they are.
