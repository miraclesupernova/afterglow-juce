## Licensing with the Afterglow JUCE SDK

This plugin is licensed with the Afterglow JUCE SDK. Keep these rules when you change it:

- Start licensing in `prepareToPlay` with `PluginSession::prepare()`, never in a constructor: hosts construct plugins while they scan, and a scan must not touch the network or the disk.
- From the audio thread, call only `PluginSession::transportPlaying()`, `PluginSession::audioEnabled()` (once per block) and `LicenseGate::process()`: everything else can lock or allocate.
- Gate audio after the effect, with `gate.process(buffer, session.audioEnabled(PluginSession::transportPlaying(getPlayHead())))`: the gate's fade must be the last thing applied, and the transport state lets the SDK wait for the transport to stop before it mutes.
- Never add muting of your own around the gate: the SDK never mutes a session during playback (only an instance that lost its floating seat is muted, after two hours and once the transport has stopped), and a licence that can't load counts as unlicensed, never as free.
- Call `LicenseController` commands, `view()` and `ActivationComponent` only from the message thread: the SDK does network calls and file IO on its own worker thread.
- Only a publishable key (`agpk_test_...` or `agpk_live_...`) goes in the plugin. Never a secret (`agsk_`) or restricted (`agrk_`) key: anyone can read a key out of a binary, and those reach the whole account.
- Define `afterglow::juce_adapter::pluginConfig()` exactly once, in one source file, returning the same values every time. The SDK calls it on its worker thread, and the feedback form calls it on the message thread, possibly at the same moment, so return constants and don't wait for a lock, a file or the network. A build without it fails to link.
- Take the account ID, product ID, publishable key and signing keys from one mode: test and live have different signing keys, and a build with keys from the other mode says it can't reach the licence server.
- Embed every key `GET /v1/signing_keys` lists, not just the active one: during a rotation a build without the next key stops verifying answers.
- Build test and live plugins from one source, with the values as compile definitions, and ship only live builds: a test build accepts only test licences.
- Date licence text with the view's clock, `View::nowUnix` (for example `headline(view, view.nowUnix)`), never the wall clock: it is the clock the licence logic decides by, so the screen agrees with the licence.
- On Linux, give every JUCE target that links `afterglow_juce` `NEEDS_CURL TRUE`, plugins (`juce_add_plugin`) and console apps such as test runners (`juce_add_console_app`) alike, and install libcurl's development package: JUCE has no HTTPS there without curl, and the module refuses to build without it.
- Pin the SDK by its release archive's SHA-256 (`URL_HASH` in `FetchContent_Declare`, from the release's `SHA256SUMS`): a pinned hash means a changed or replaced archive can't reach your build.
- Keep `PluginConfig::apiBase` at its default, `https://api.afterglow.audio`, in anything you ship.
- Set `PluginConfig::offersTrial = false` if the product has no trial, so the screen doesn't offer one.
- For user feedback, make `PluginFeedback` (SDK 0.11.0 or later) a member of the `AudioProcessor`, never of the editor or a static, and call `open()` on the message thread: what the user typed, and a message on its way, must outlive the editor and go with the plugin.
- Don't ship an AUv3: it is sandboxed and can't share the licence file with the other formats.
- Test in test mode first: an `agpk_test_` key, test signing keys and a test licence. Live keys are for the build you ship.

Docs: [JUCE SDK](https://docs.afterglow.audio/docs/juce-sdk), [Licensing in your plugin](https://docs.afterglow.audio/docs/juce-sdk-licensing), [SDK reference](https://docs.afterglow.audio/docs/juce-sdk-reference), [Hardening your plugin](https://docs.afterglow.audio/docs/sdk-hardening), [Test mode](https://docs.afterglow.audio/docs/test-mode). Every docs page as one plain-text file: <https://docs.afterglow.audio/llms-full.txt>.
