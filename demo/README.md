# Afterglow Demo

A gain effect gated by an Afterglow licence, as VST3, AU, CLAP, Standalone and, on macOS and Windows with JUCE 8 or later, AAX: the worked example of `afterglow_juce`. Built by the SDK's `dev` preset (`AFTERGLOW_BUILD_JUCE`).

- **Seller:** pass the cache variables listed at the top of `CMakeLists.txt` with `-D` when you configure: `AFTERGLOW_DEMO_ACCOUNT`, `AFTERGLOW_DEMO_PRODUCT`, `AFTERGLOW_DEMO_KEY` (a publishable key), `AFTERGLOW_DEMO_SIGNING_KEYS` and, for another API, `AFTERGLOW_DEMO_API`. Unset, the plugin shows `BAD_CONFIG` and passes no audio.
- **What it shows:** `PluginSession` latched in `prepareToPlay`, `LicenseGate` after the processing, and the `ActivationComponent` in the editor.
- **On Windows:** JUCE builds no AU there, so the demo is VST3, CLAP, AAX and Standalone. Configure with the Visual Studio generator and build with `--config Debug`.
- **Artefacts:** `build/dev/demo/AfterglowDemo_artefacts/`. A plain build never installs.
- **Projucer:** `AfterglowDemo.jucer` is the same plugin as a Projucer project (VST3, AU and Standalone; no CLAP), with the module added from `../afterglow_juce` and JUCE's modules from Projucer's global path. Its seller is unset, so it shows `BAD_CONFIG` until you give `DemoConfig.cpp` its values or set them as preprocessor definitions. It has its own plugin code (`AgDj`), so a host never takes it for the CMake build. Its module list is JUCE 9's: on JUCE 7 or 8, remove `juce_audio_processors_headless`, which those releases don't have.
- **One build folder:** the demo's settings live in the `dev` preset's CMake cache, which the SDK's tests share, so they stay until you set them again.
