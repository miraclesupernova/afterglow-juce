# afterglow_juce

JUCE module that adapts `afterglow-core` to plugins:

- `LicenseController`: headless, one per binary, `Licensing` on one worker thread. The state goes to the audio thread through lock-free atomics.
- `PluginSession`: one per plugin instance, the latched audio permission.
- `LicenseGate`: a time-based, click-free gain ramp.
- `ActivationComponent`: the screens. Their words are in `Messages.h`. Sign in with your account opens the approval page in the system browser; a host that opens links its own way passes `setPageOpener`.
- `JuceTransport`: the client API. On Apple an `NSURLSession` of its own (`JuceTransportApple.mm`); elsewhere `juce::WebInputStream` (`JuceTransportWeb.cpp`). `afterglow_juce.mm` is the unity source JUCE compiles on Apple instead of `afterglow_juce.cpp`.

**Use:** add the folder with `juce_add_module`, link `afterglow_juce`, and define `afterglow::juce_adapter::pluginConfig()` (`PluginConfig.h`). `../demo` is the worked example. On Linux the plugin needs `NEEDS_CURL TRUE` in `juce_add_plugin`: JUCE has no HTTPS there without curl, and `CurlCheck.h` stops the build without it.

**Tests:** `tests/`, built by the SDK's `dev` preset (`AFTERGLOW_BUILD_JUCE`). The controller is tested on the core's fake API and the transport against a local HTTP server. The `[real-api]` case runs against a live API when these are set, and is skipped otherwise: `AFTERGLOW_LIVE_API` (the API's base URL), `AFTERGLOW_LIVE_ACCOUNT`, `AFTERGLOW_LIVE_PRODUCT`, `AFTERGLOW_LIVE_KEY` (a test-mode publishable key), `AFTERGLOW_LIVE_KEYS` (the signing keys as space-separated `kid:base64url` pairs) and `AFTERGLOW_LIVE_SERIAL` (an unused serial for the product, which the test activates and deactivates).

**Platforms:** macOS and Linux; Windows pending its first run on Windows (`afterglow-platform`).
