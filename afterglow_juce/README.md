# afterglow_juce

The JUCE module, and the whole SDK: a plugin adds this folder and nothing else. JUCE compiles
`afterglow_juce.cpp` (`.mm` on Apple: the adapter), `afterglow_juce_core.cpp` (the core in `core/`
and this system's adapters in `platform/`, in one unit), and `afterglow_juce_monocypher.cpp` and
`afterglow_juce_ed25519.cpp` (Monocypher, in `third_party/`, as upstream ships it). The adapter:

- `LicenseController`: headless, one per binary, `Licensing` on one worker thread. The state goes to the audio thread through lock-free atomics. `Backend.h` is the ports it runs on; `MachineBackend.cpp` is its backend on this computer's real IO. `LicenseControllerUpdates.cpp` holds the update check, the beta opt-in and skipping a version.
- `UpdateDownload`: the offered update's installer, fetched into Downloads on a thread of its own and checked against its published size and SHA-256. Never run.
- `Diagnostics.h`: the report "Copy diagnostics" copies, and the lines `PluginConfig::onDiagnostic` gets; `CallLog.h` records the server calls they show. Never a secret or a personal value.
- `PluginSession`: one per plugin instance, the latched audio permission.
- `LicenseGate`: a time-based, click-free gain ramp.
- `ActivationWindow`: the screens in a window of their own, for a "Licence..." menu item.
- `ActivationComponent`: the screens. `UpdateRow` is the update offer and its download on them.
- `ScreenText` (`ScreenTextCatalogue.h`): the screens' words and their translation, by message ID.
- `Branding`: the plugin's accent, theme, logo, what the trial includes and the Powered by line
  (`PoweredByLink`). Their words are in `Messages.h`. Sign in with your account opens the approval page in the system browser; a host that opens links its own way passes `setPageOpener`.
- `JuceTransport`: the client API. On Apple an `NSURLSession` of its own (`JuceTransportApple.mm`); elsewhere `juce::WebInputStream` (`JuceTransportWeb.cpp`). `afterglow_juce.mm` is the unity source JUCE compiles on Apple instead of `afterglow_juce.cpp`.

**Use:** add the folder with `juce_add_module` and link `afterglow_juce`, or add it in Projucer with "Add a module from a specified folder"; then define `afterglow::juce_adapter::pluginConfig()` (`PluginConfig.h`). `../demo` is the worked example. On Linux the plugin needs `NEEDS_CURL TRUE` in `juce_add_plugin`: JUCE has no HTTPS there without curl, and `CurlCheck.h` stops the build without it.

**Tests:** `tests/`, built by the SDK's `dev` preset (`AFTERGLOW_BUILD_JUCE`). The controller is tested on the core's fake API and the transport against a local HTTP server. The `[real-api]` case runs against a live API when these are set, and is skipped otherwise: `AFTERGLOW_LIVE_API` (the API's base URL), `AFTERGLOW_LIVE_ACCOUNT`, `AFTERGLOW_LIVE_PRODUCT`, `AFTERGLOW_LIVE_KEY` (a test-mode publishable key), `AFTERGLOW_LIVE_KEYS` (the signing keys as space-separated `kid:base64url` pairs) and `AFTERGLOW_LIVE_SERIAL` (an unused serial for the product, which the test activates and deactivates).

**Platforms:** macOS, Linux and Windows. `tests/self_contained.cmake` fails the build's tests if a source here includes anything outside the folder.
