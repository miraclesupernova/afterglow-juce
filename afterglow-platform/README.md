# afterglow-platform

The core's ports on the operating system, with no JUCE: `FileStorage` (the licence file, replaced atomically), `FileLock` (an exclusive `flock` with a deadline), `PlatformFingerprint` (the raw machine ID), `SystemClock` and `SystemEntropy` (nonces), and the licence folder (`paths.hpp`).

- **macOS and Linux.** CMake skips this library on other systems.
- **The home folder is the password database's,** never `$HOME`, which a sandbox points into its container. On Linux `$XDG_DATA_HOME` is ignored for the same reason (Flatpak, Snap).
- **Readers never lock.** Writers hold `FileLock` around `FileStorage::write`, which replaces the file atomically, so a read sees the old file or the new one.
- **Tests:** `cmake --preset dev && cmake --build --preset dev && ctest --preset dev` runs them with the core's. They fork processes to hold the lock, race a reader against a writer, and check the machine ID against `ioreg` or `/etc/machine-id`.
