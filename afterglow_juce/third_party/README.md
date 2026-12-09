# Third-party code

## Monocypher 4.0.3 (`monocypher/`)

Tokens are signed with Ed25519 as RFC 8032 defines it, over SHA-512. Monocypher's default
`crypto_eddsa_*` functions use BLAKE2b and cannot verify them. Its optional module,
`monocypher-ed25519.c`, is SHA-512 Ed25519 (`crypto_ed25519_check`), which can.

Vendored files: `src/monocypher.{c,h}` and `src/optional/monocypher-ed25519.{c,h}` from the
release tarball, plus `LICENCE.md` (BSD-2-Clause or CC0-1.0, at our choice).

- **Source:** `https://monocypher.org/download/monocypher-4.0.3.tar.gz`, SHA-512
  `40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965`,
  as published in `monocypher-4.0.3.tar.gz.sha512`.
- **One change:** the `crypto_` prefix is renamed `afterglow_crypto_` in all four files, as
  the author's `change-prefix.sh` does. A plugin that links its own Monocypher, or another
  vendor's SDK that does, then cannot collide with ours at link time. The library is also
  built with hidden visibility.
- **How the module compiles it:** `../afterglow_juce_monocypher.cpp` and
  `../afterglow_juce_ed25519.cpp`, one unit per file as upstream builds them, as C++ (the header
  gives the functions C linkage). `vendored_begin.h` and `vendored_end.h` turn every warning off
  around them, so the plugin's warning flags, meant for its own code, never fail on this.

To update: download the new tarball, check its SHA-512 against the published one, copy the
same four files and the licence, rename the prefix, and run the tests (the token vectors
cover the Ed25519 path).

No OpenSSL and no AES: offline licence files are signed, not encrypted.

## Lucide icons (`lucide/`)

The licence window's icons: the SVG path data of the Lucide icons its design names (alert,
bag, check, clock, copy, download, external link, file down, file up, key, refresh, trash,
user, users, warning, wifi off, x circle and the waveform of the default logo), on Lucide's 24
by 24 grid. `Icons.cpp` parses them with `juce::Drawable::parseSVGPath` and strokes them at
the window's sizes; no SVG file or font is loaded at run time.

- **Source:** `https://lucide.dev`, the icons' published SVGs. Only the path data is copied;
  a circle is written as two arcs so one parser reads every icon.
- **Licence:** ISC (`lucide/LICENSE`), which asks that the copyright notice and permission
  notice travel with copies. They are in `lucide/LICENSE` and at the top of
  `lucide/lucide_icons.h`.

To add an icon: copy its path data from lucide.dev into `lucide_icons.h`, add it to `Icon`
in `../Icons.h`, and draw it in a test.
