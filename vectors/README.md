# Shared test vectors

Afterglow's server and this SDK must agree byte for byte on serials, device fingerprints,
offline files, signed tokens and the colours derived from a merchant's accent. The server's tests are the source of truth: they generate the
files here and fail if a file is stale, and the C++ tests read the same files. A change on
either side that breaks agreement fails a test.

Files are tab-separated, one case per line. A line starting with `#` and a space is a comment
(in `palette.tsv`, a colour starts with `#` too).

| File | What | Read by |
|---|---|---|
| `serials.tsv` | serial parsing | `serial_test.cpp` |
| `tokens.tsv` | signed tokens | `token_test.cpp` (Monocypher's SHA-512 Ed25519) |
| `claim_text.tsv` | the owner's claims (`customer_name`, `customer_email`) decoded | `token_test.cpp` |
| `offline.tsv` | offline request and licence files | `offline_file_test.cpp` |
| `fingerprints.tsv` | device IDs from the system's machine ID | `fingerprint_test.cpp` |
| `device_ids.tsv` | device IDs from the seller's own ID and from the computer's name | `device_ids_test.cpp` |
| `coverage.tsv` | release coverage (`updates_until`, `max_major`) and version parsing | `coverage_test.cpp` |
| `palette.tsv` | an accent's button colours on each theme | `branding_test.cpp` |
| `client_codes.tsv` | every code the client API can answer a plugin, with its HTTP status and the routes that answer it | `client_codes_test.cpp` |
| `client_limits.tsv` | the longest value the client API may put in each field a plugin only keeps, shows or sends back | `api_limits_test.cpp` |
| `content.tsv` | content keys, the claim that carries them and the files sealed with them | `content_test.cpp` |
| `emails.tsv` | addresses the server and the SDK both take, and both refuse | `feedback_test.cpp` |

`tokens.tsv` header lines give the key ID, the public key (base64url), the verification
time, what the verifying client expects (`expect_sub`, `expect_prd`, `expect_aud`,
`expect_mode`, `expect_dev`, `expect_nonce`) and the allowed clock skew. Each case is
`name<TAB>token<TAB>expected`, where expected is the exact claims JSON or `INVALID`. In
the token column, `<CR>` and `<LF>` stand for those bytes. Verify
every case the way the server's verifier does:

- **Accept** a valid result, a signed denial (`valid:false`: a good token carrying the
  server's "no"), a floating seat with `lease_until`, a trial with `trial: true`,
  an offline file's token with `offline: true` and an expiry years out, a token
  with `ent` (entitlement codes, sorted and space-separated, as OAuth's `scope`),
  `updates_until` and `max_major`, a subscription's `subscription`, `paid_through`,
  `grace_until` and `owned`, a trial's `trial_until`, the licence's owner in `customer_name` and
  `customer_email`, the sealed `content_keys`, the ends of codes paid per period in
  `ent_until` (`code=unix seconds`, space-separated), a token issued at the skew limit, and a
  payload with spaces between its JSON tokens or before the object (JSON allows them; only
  after the object are they refused). Those fifteen (`lease_until`, `trial`, `offline`, `ent`,
  `updates_until`, `max_major`, `subscription`, `paid_through`, `grace_until`, `owned`,
  `trial_until`, `customer_name`, `customer_email`, `content_keys`, `ent_until`) are
  the only optional claims.
- **Ignore** a claim you don't know, whatever its JSON value (nested at most 8 deep), unless
  the token's `crit` names it; a near-miss spelling (`Trial`, `DEV`) is such a claim, not the
  known one. Accept a `crit` naming only claims you know: the claims read as without it.
- **Reject:**
  - an `alg` other than `EdDSA` (including `none`, and HS256 keyed with the public key);
  - a header that is not byte for byte `{"alg":"EdDSA","kid":"<kid>","typ":"JWT"}` (upper
    case, repeated, reordered or extra keys, whitespace, a wrong `typ`), or an unknown `kid`;
  - non-canonical base64url (padding, non-zero trailing bits), or any byte other than the
    base64url alphabet and the two dots (the server's decoder skips CR and LF, and the signature part
    is unsigned, so a line break there would be a second spelling of a valid token);
  - a signature whose scalar is not reduced (`S + L`: the same equation, which lenient
    Ed25519 verifiers accept);
  - tampering;
  - a payload that is not printable ASCII (0x20 to 0x7E, so no tab, no non-ASCII byte) or
    holds a backslash (no escapes, in keys or values), or that is not exactly one JSON object
    with exact, unique keys and every required claim present with its JSON type (a known
    claim is never `null`; `trial` and `offline` are booleans, `ent` a string, `updates_until`
    and `max_major` integers);
  - an unknown claim whose value is not JSON or nests deeper than 8, or that repeats;
  - a `crit` that is not a non-empty array of distinct strings, each naming a claim in the
    payload and none of them `crit`, or one naming a claim you don't know (it restricts use,
    and a verifier that can't honour it must not grant);
  - a wrong `iss`, expiry at the exact instant, or an `iat` more than the skew ahead
    (`max_offline_clock_skew_seconds`, a day, for a token with `offline: true`: an
    air-gapped clock is never synced);
  - a token for another device, licence, product, account, mode or request (nonce), or one
    with an empty `sub` (an activation's `NOT_FOUND`) checked against a known licence;
  - oversized input.

**The activation answer** is the one check without an expected `sub`: the
plugin activating by serial learns the licence from the token. Accept it only with the
request's nonce, and only when every other binding holds; a stored token is always checked
against its licence.

## Serials

`serials.tsv` is the source of truth for both sides. It is **generated** by the server's tests,
checked for drift there, and read by `afterglow_juce/core/tests/serial_test.cpp`. Each line is `input<TAB>expected`, where expected is the
canonical serial or `ERROR`; `<NBSP>`, `<TAB>`, `<CR>`, `<LF>`, `<VT>`, `<FF>` and `<U+XXXX>` stand for those characters. Blank input is an error on both sides.

A *blank* is a character a copy picks up unseen: a space that doesn't break (U+00A0, common when
pasting from HTML email, U+2007, U+202F), a zero-width character or direction mark (U+200B to
U+200F, U+2060), the soft hyphen (U+00AD) and the byte order mark (U+FEFF). A *dash* is what a word
processor makes of `-`: U+2010 to U+2015 and U+2212.

Rules (letters are folded in ASCII only, so Unicode case folding can never make the two sides
disagree):

1. Trim ASCII whitespace and blanks from both ends.
2. A serial is an Afterglow serial if it starts with `AGW` (ASCII, any case). Otherwise it is a
   serial imported from another system: opaque, trimmed only, never rejected locally.
3. After `AGW`, skip separators (`-`, space, tab, blanks, dashes); uppercase ASCII; read `I`/`L` as `1`
   and `O` as `0`; any other non-Crockford byte is an error. Exactly 20 symbols.
4. Check symbol over the first 19 symbol values: `s = 0; for v: s = gf2(s) XOR v;
   check = alphabet[gf2(s)]`, where `gf2` multiplies by x in GF(32) with modulus
   `x^5 + x^2 + 1` (shift left; if bit 5 is set, XOR `0x25`). Alphabet
   `0123456789ABCDEFGHJKMNPQRSTVWXYZ`.
5. Canonical form: `AGW-` plus four groups of five.

This detects every single-symbol substitution and every adjacent or one-apart transposition,
including swaps with the check symbol.

| Payload (19 symbols) | Check |
|---|---|
| `0000000000000000000` | `0` |
| `1000000000000000000` | `6` |
| `ZZZZZZZZZZZZZZZZZZZ` | `T` |
| `ABCDEFGHJKMNPQRSTVW` | `R` |
| `7K3M9P2QX4RT8VW1HJ6` | `W` |

## Offline files

`offline.tsv` holds device request files (what the plugin writes) and licence files (what the
customer brings back). Each line is `kind<TAB>name<TAB>input<TAB>expected`. The kind is
`request` or `license`. In inputs, `<LF>`, `<CR>` and `<TAB>` stand for those bytes. Expected
is `ERROR`, or JSON: `{"device","nonce","product"}` for a request, and
`{"credential","token"}` for a licence file. The rules:

1. The input is at most 16 KiB. Lines end in LF, optionally after a CR, and each line is
   trimmed of spaces and tabs.
2. Text before the `-----BEGIN AFTERGLOW …-----` line and after its `-----END …-----` line is
   ignored. Between those lines, every line is printable ASCII and none starts with `-----`.
3. Headers are `Key: value`: the exact key, case included; each key once; in any order; no
   empty value. A key the reader doesn't know is ignored. `Version` is `1`. `Expires` is `YYYY-MM-DDTHH:MM:SSZ` and a real
   UTC date and time (no fractions, no offsets: exactly what the server writes).
4. A request has headers only: `Version`, `Product`, `Device`, `Nonce`, and optionally the
   device details `Computer`, `OS`, `Host`, `Format` and `Plugin-Version`, and the version of
   the SDK that wrote it, `SDK`. Its values follow
   the API patterns. A licence file has headers (`Version`, `License`, `Product`, `Device`,
   `Expires` in RFC 3339, `Credential`), then one empty line, then the token's lines. Those
   lines join into the token, and no further line may be empty.
5. From a licence file, use only the credential and the token. Verify the token as the answer
   to the pending request: no `expect_sub`, and the request's nonce.

The plugin writes a request byte for byte as the server would: the four required headers,
then the details it knows, in the order above (the vectors have no `SDK`).

## Device fingerprints (spec v1)

`fingerprints.tsv` lines are `account<TAB>platform<TAB>machine ID<TAB>expected`, where expected
is the device ID or `ERROR`. In the machine ID, `<TAB>`, `<LF>` and `<CR>` stand for those
bytes. The rules: trim ASCII whitespace, drop one pair
of braces, upper-case ASCII, require 16 to 128 hex digits and dashes (at least 16 hex digits),
refuse placeholders, then `agd1_` + hex(SHA-512("afterglow-device-v1\n" + account + "\n" +
platform + "\n" + ID))[first 16 bytes].

## Claim text

`customer_name` and `customer_email` carry text, which may be any UTF-8, in a payload that must stay
printable ASCII without a backslash. Each is percent-encoded: a byte stands for itself when it is
printable ASCII other than `"`, `%`, `&`, `<`, `>` and `\`, and every other byte is `%` and two
upper-case hex digits. `claim_text.tsv` is `encoded<TAB>decoded`, where decoded is written with `%`
and every byte past `~` escaped (so the file stays ASCII), or `INVALID`; `<DEL>` stands for byte
0x7F. Refuse a stray `%`, lower-case hex, an escape of a byte that stands for itself, a raw byte
that should have been escaped, and text that is not UTF-8 or holds a control character (C0, DEL or
C1). A refused claim reads as empty: the token itself stays good, since the claims only inform.

## Client codes

`client_codes.tsv` lists what the client API can answer a plugin: each line is
`code<TAB>HTTP status<TAB>routes`. A status of `200` is a result code, carried in the answer or
in its signed token; any other status is an error, with the code in `error.code`. The routes are
the API's operation IDs, separated by spaces; `result` stands for the result codes and `every`
for an error any client route can answer. The server's tests write the file from the API's own
description and fail when it is stale, so a code the server gains appears here, and
`client_codes_test.cpp` then fails until the licence window has a sentence for it.

## Client limits

`client_limits.tsv` lists `field<TAB>length`: the `maxLength` that the API's description gives a
field of the client API's answers. An installed plugin takes a value of that length and refuses a
longer one, whatever the value looks like within a few rules (visible characters, an ID's prefix),
and `api_limits_test.cpp` tries both on each. So a limit can go down, never up: raising one would
break every plugin already shipped. The server's tests write the file, and check that the values
the server makes up fit.

## Content

`content.tsv` holds, by its first field:

- `key`: a content key as the console shows it, its ID and its 32 bytes (base64url).
- `claim`: a `content_keys` claim with the device credential, licence, product and device to open it
  with, and the keys that come out, or `INVALID`.
- `file`: a sealed file (base64url) and what opening it with the keys above gives: the content,
  `NO_KEY` or `DAMAGED`.

A claim is a 24-byte nonce, the keys under XChaCha20-Poly1305, and the tag. The encryption key is
BLAKE2b-256 of `afterglow content keys v1` keyed with the credential; the associated data is that same
text, the licence, the product and the device, joined by newlines. A file is `AFGLCT01`, the key's
8-byte ID, a 24-byte nonce, the content under XChaCha20-Poly1305 and the tag, with the first 16 bytes
as associated data. The file is generated by the command-line tool's tests.

## Emails

`emails.tsv` lists addresses with `ok` or `no`: what the server says of each, and what the SDK
says before it sends one. An address needs a name, one `@`, and a domain with a dot in it that
neither starts nor ends with one, so `mira@example` is refused on both sides. The file is kept
by hand; add a line when either side's rule changes.
