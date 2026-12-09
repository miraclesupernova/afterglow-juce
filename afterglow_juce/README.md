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
- `ActivationComponent`: the licence window's screens. A header (logo, product and version, headline), a body for the state and a foot (Copy diagnostics, Powered by). `ScreenModel` decides what each state shows (its body, badge and callout); `ActivationStates.cpp` shows those parts, `ActivationLayout.cpp` and `ActivationBodies.cpp` place them at any size from 440 by 380 up, `ActivationPaint.cpp` draws the cards, callouts and overlay, `ActivationKeys.cpp` holds the keys, the focus ring and the remove sheet, `ActivationLook.cpp` the words and colours, `ActivationFiles.cpp` the offline files. `ScreenParts` are the window's own parts: `ScreenLabel`, `SegmentedControl` (the Activate, Free trial and Offline tabs) and `ConfirmSheet`. These, `ScreenModel` and the logo tile's choice (`Logo.h`) live in `afterglow::juce_adapter::detail`: not the SDK's API, and free to change in any release. `UpdateRow` is the update offer and its download on them.
- `ScreenPreview.h`: `previewScreens()` draws every state of the screens to PNG files in the plugin's branding, for a designer to review at once; `forEachScreenState()` hands each to a plugin's tests.
- `ScreenText` (`ScreenTextCatalogue.h`): the screens' words and their translation, by message ID.
- `Theme` (`Theme.h`, `ThemeDerive.cpp`): every value the window draws with, derived from an appearance, an accent and a background (`deriveTheme()`, `themeFor()`); `themeIssues()` checks its colour pairs against WCAG AA. `Branding`: the plugin's accent, appearance, background, colours, font faces (`Branding::FontFace`), logo, product name and version, background painter, what the trial includes, the Powered by line and `adjustTheme` for any token; `BrandingContrast.cpp` checks it (`contrastIssues()`). `SkinLookAndFeel` draws it, each button by its `ButtonRole`, in the system's fonts (`SkinFonts.cpp`) unless the plugin gives its own. `Icons` draws the window's Lucide icons (`third_party/lucide`). The Powered by link is a `PoweredByLink`. Their words are in `Messages.h`. Sign in with your account opens the approval page in the system browser; a host that opens links its own way passes `setPageOpener`.
- `Logo.h`: what the logo tile shows, the first there is: `Branding::logo`; the logo the build embedded with `afterglow_juce_licence_logo()` (`cmake/AfterglowLicenceLogo.cmake`); the plugin's own icon, read from its bundle on macOS or its `IDI_ICON1` resource on Windows (`platform/`'s `module_icon.hpp`; JUCE puts `ICON_BIG`/`ICON_SMALL` there for every format but CLAP, whose bundle carries the CLAP logo instead, and Linux has none); the product name's first letter on the accent; a waveform.
- `JuceTransport`: the client API. On Apple an `NSURLSession` of its own (`JuceTransportApple.mm`); elsewhere `juce::WebInputStream` (`JuceTransportWeb.cpp`). `afterglow_juce.mm` is the unity source JUCE compiles on Apple instead of `afterglow_juce.cpp`.

**Use:** add the folder with `juce_add_module` and link `afterglow_juce`, or add it in Projucer with "Add a module from a specified folder"; then define `afterglow::juce_adapter::pluginConfig()` (`PluginConfig.h`). `../demo` is the worked example. On Linux the plugin needs `NEEDS_CURL TRUE` in `juce_add_plugin`: JUCE has no HTTPS there without curl, and `CurlCheck.h` stops the build without it.

**Logo from CMake:** to set the licence window's logo without code, embed an SVG (or a square PNG) in the plugin's target, the one `juce_add_plugin` names, which every format builds from. Through `FetchContent` the function is already defined; with the folder copied in, include it first. `Branding::logo` set in code still wins.

```cmake
include(path/to/afterglow_juce/cmake/AfterglowLicenceLogo.cmake) # not needed with FetchContent
afterglow_juce_licence_logo(MyPlugin Resources/logo.svg)
```

**Tests:** `tests/`, built by the SDK's `dev` preset (`AFTERGLOW_BUILD_JUCE`). The controller is tested on the core's fake API and the transport against a local HTTP server. `afterglow_juce_logo_tests` is a second program built with `afterglow_juce_licence_logo()` and `tests/fixtures/licence_logo.svg`. The `[real-api]` case runs against a live API when these are set, and is skipped otherwise: `AFTERGLOW_LIVE_API` (the API's base URL), `AFTERGLOW_LIVE_ACCOUNT`, `AFTERGLOW_LIVE_PRODUCT`, `AFTERGLOW_LIVE_KEY` (a test-mode publishable key), `AFTERGLOW_LIVE_KEYS` (the signing keys as space-separated `kid:base64url` pairs) and `AFTERGLOW_LIVE_SERIAL` (an unused serial for the product, which the test activates and deactivates).

**Platforms:** macOS, Linux and Windows. `tests/self_contained.cmake` fails the build's tests if a source here includes anything outside the folder.
