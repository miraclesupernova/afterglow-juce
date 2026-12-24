# cmake

The JUCE releases that the SDK's own build compiles the module's tests and the demo plugin against.

`AfterglowJuce.cmake` pins the oldest and newest release of each JUCE major version, plus 9.0.3, each by its tarball's SHA-256, and fetches the one you choose with `AFTERGLOW_JUCE_VERSION` (the newest by default). It also fetches clap-juce-extensions, and defines `afterglow_werror`, which turns warnings into errors in our sources but not in JUCE's.

A plugin that adds the SDK brings its own JUCE and never includes this file.

**Use:** configure with `-DAFTERGLOW_BUILD_JUCE=ON` (the `dev` preset does), and optionally `-DAFTERGLOW_JUCE_VERSION=8.0.17-security`. To build against a JUCE checkout already on disk, pass `-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE`.

**Test:** build and run the tests once for each pinned release, each in its own build folder. CI (`.github/workflows/ci.yml`) does the same, on Linux, macOS and Windows.

**Add a release:** add its `_afterglow_juce_sha256_<tag>` line to `AfterglowJuce.cmake`, and its tag to the `juce` matrix in `.github/workflows/ci.yml`. Keep the two lists the same.
