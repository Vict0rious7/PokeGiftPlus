# Core/Tls

The SSL 3.0 server a Nintendo DS talks to, plus the certificate work it needs: PKCS#12 import of the user's Wii
certificate and generation of the server certificate the DS accepts (nds-constrain't). Plain C++20, no Qt, no
exceptions across the API, sans-IO (the caller owns the sockets). The API is the contract in `docs/DESIGN.md`;
the header is `Tls.hpp` (`#include <Core/Tls/Tls.hpp>` from the app).

```
cmake -S Core/Tls -B build-tls -G Ninja && cmake --build build-tls && ctest --test-dir build-tls
Core/Tls/tools/interop.sh path/to/WII_NWC_1_CERT.p12        # the real-client check, see below
```

From the top level, `add_subdirectory(Core/Tls)` gives the static library `PokeGiftPlusTls` (tests are built
there only with `-DPOKEGIFTPLUS_TLS_TESTS=ON`). `-DPOKEGIFTPLUS_TLS_SANITIZE=ON` builds everything with ASan + UBSan.

## Crypto base: Mbed TLS 2.28.10

Vendored, unmodified, in `External/mbedtls` (only the 36 source files used; licence in `LICENSES/`), configured by
`External/mbedtls/config/pokegiftplus_mbedtls_config.h`.

Why:

- The DS speaks only SSL 3.0 with RSA key exchange and RC4-SHA / RC4-MD5. Mbed TLS removed SSL 3.0 and ARC4 in 3.0,
  so the 2.x line is the last with both. **2.28** was its long-term branch, maintained until the end of 2024
  (2.28.10 is the final release); 2.16 stopped in 2021. Same SSL 3.0 code, three more years of fixes (RSA
  decryption, bignum, X.509 parsing).
- Portable C99 with no dependencies. Core/Tls + Mbed TLS build without warnings on clang (macOS arm64), gcc 12
  (Debian bookworm) and MinGW-w64 (Windows cross-build); MSVC is not checked yet (first run: the app's Windows CI).
  Apache-2.0, compatible with the app's GPL-3.0.
- Writing the SSL 3.0 layer by hand (as WiiLink's `wfc-server` does) would still need RSA, bignum, ASN.1 and X.509
  parse/write: more code of our own in the security-critical path, for no gain. Mbed TLS also brings the robustness
  (record parsing, Bleichenbacher countermeasures) the tests exercise.

What Core/Tls adds on top, because Mbed TLS lacks it:

- **RC2** (RFC 2268, `Rc2.cpp`): the Wii p12 encrypts its certificate with `pbeWithSHA1And40BitRC2-CBC`.
- **PKCS#12** container walk, KDF (RFC 7292 B.2, no length limits), PBE (RC2-40/128, 2/3-key 3DES, RC4) and
  PBES2 (PBKDF2 + AES-CBC / 3DES, OpenSSL 3's default), MAC check with SHA-1/224/256/384/512 (`Pkcs12.cpp`).
- **Certificate writer** (`ServerCreds.cpp`): Mbed TLS's writer re-encodes names from strings (as UTF8String); the
  issuer must be the Wii certificate's subject **byte for byte** (PrintableString, IA5String), so the TBS is built
  directly with the Wii subject copied in.
- Randomness from the OS (`arc4random_buf`, `getrandom`, `BCryptGenRandom`), and `std::mutex`-based Mbed TLS mutexes
  so one `ServerContext` can be shared between threads.

## The DS quirks handled

| Quirk (v1: stunnel + patched OpenSSL 1.1.1w) | Here |
|---|---|
| SSL 3.0 only, RC4-SHA / RC4-MD5, "security level 0" | Server min = max = SSL 3.0, only those two suites, ARC4 enabled. |
| The DS's choice of suite (stunnel left OpenSSL at **client** preference) | `MBEDTLS_SSL_SRV_RESPECT_CLIENT_PREFERENCE`: the client's first RC4 suite wins. |
| `DONT_INSERT_EMPTY_FRAGMENTS` | Nothing to do: Mbed TLS never inserts empty fragments, and RC4 is a stream cipher. |
| The DS never sends close_notify (`TIMEOUTclose = 0`) | `close()` queues our close_notify and never waits; afterwards input is ignored, not an error. A TCP close with no alert is clean: `failed()` stays false. |
| Certificate chain: server cert + Wii NWC cert | `ServerCreds.chainPem` = both; Mbed TLS sends the whole chain in Certificate. |
| `make-certs.sh` (OpenSSL 3 `x509 -req -sha1 -days 3650`) | Same layout field for field: X.509 v3, 20-byte random serial, sha1WithRSA, issuer = Wii subject bytes, 3650 days from now, subject `CN=*.*.*` (UTF8String), 1024-bit RSA e=65537, SKI = SHA-1 of the key, AKI = the Wii SKI, nothing else. `interop.sh` diffs the ASN.1 structure against one made by `make-certs.sh`'s commands. |
| Clients offering TLS 1.x | Negotiated down: they get an SSL 3.0 ServerHello. One that refuses gets the error "client aborted with alert protocol_version (70): it refuses SSL 3.0". SSLv2-format hellos are accepted too. |

The DS's own ClientHello, as WiiLink's `wfc-server` (`nas/tls.go`) shows it: record `16 03 00 00 2F`, SSL 3.0, no
session id, two RC4 suites, null compression, no extensions; then ClientKeyExchange (no length prefix, SSL 3.0
style) + ChangeCipherSpec + Finished in one write. The tests include an independent, hand-written client of exactly
that shape (`tests/DsClient.cpp`, its own SSL 3.0 PRF/MAC/Finished code).

## Using it from the app

- **Lifetime:** one `ServerContext` per set of creds, created once; it must outlive every `ServerSession` made from
  it. Recreate it (new sessions only) when the user imports another certificate.
- **Threads:** `ServerContext` is immutable and safe to share. A `ServerSession` is one connection, used by one
  thread at a time; it never blocks. The RSA key's blinding state is guarded by a mutex inside Mbed TLS.
- **Per connection:** on readable, `feed()` what was read, then write `takeOutgoing()` (even when `feed()` returned
  false: it may hold a fatal alert), then `takePlaintext()` for the HTTP request. To answer, `send()` then
  `takeOutgoing()`. For HTTP/1.0: `send(response)`, `close()`, write `takeOutgoing()`, then close the socket
  yourself once written. `send()` before `handshakeDone()` is queued and goes out right after the handshake.
- **Timeouts:** none inside (sans-IO). Give each connection an idle timeout in the app (10 to 30 s is plenty; v1
  used stunnel's idle timeout) and close it; a half-finished handshake needs no cleanup beyond destroying the session.
- **Memory:** about 35 KB per session (two 16 KB record buffers), a few KB more during the handshake. Unread
  plaintext is capped at 4 MiB per session (then the session fails).
- **CPU:** one RSA-1024 private-key operation per handshake (about a millisecond); RC4 after that.
- **Errors:** `error()` is a sentence for the UI followed by the Mbed TLS code in brackets, e.g.
  `client offered no RC4 cipher (this server only speaks SSL 3.0 with RC4-SHA or RC4-MD5, like the DS) [mbedtls -0x7380 ...]`.
  Cut at `" ["` to show only the sentence. Certificate rejections (`bad_certificate`, `unknown_ca`, ...) add a hint
  to check the Wii certificate; plain HTTP on 443 is recognised.
- **Import errors:** wrong password → "wrong password (the file's integrity check failed)"; key and certificate
  that do not belong together, empty, truncated or corrupted files each have their own sentence.

## Tests

`ctest` runs `tls_tests` (46 cases, about 2 s) and, when an `openssl` CLI is found at configure time, imports p12
files it writes in the build tree (legacy RC2-40/3DES like the Wii's, and OpenSSL's default PBES2/AES):

- RC2 known answers (RFC 2268 and OpenSSL's vectors, and RC2-CBC against `openssl enc`), PKCS#12 KDF vectors
  (published ones and an independent implementation), PBE round trips, DER reader bounds.
- PKCS#12 import of a Wii-shaped file built at test time (never the real one): every legacy scheme, CA certificate
  first, plain key bag, SHA-256 MAC, non-ASCII and empty passwords, wrong password, mismatched key, every
  truncation, random corruption. PEM pair route (PKCS#1 and PKCS#8 keys).
- `makeServerCreds` checked field by field after parsing, signature verified with the fake Wii key.
- Handshakes with an Mbed TLS client (RC4-SHA, RC4-MD5, client preference, 200 KB each way, one byte per `feed()`,
  early `send()`, close_notify both ways and none), TLS 1.2 client negotiated down, TLS-only client, the DS-shaped
  client (both suites, chain on the wire = server + Wii, fragmented feeds), 48 handshakes on 6 threads sharing a
  context.
- Robustness: garbage, plain HTTP, oversized/empty/out-of-order records, every split of a ClientHello, no RC4
  offered, TLS 1.0-1.2 hellos with extensions, SSLv2 hello, tampered Finished and data, API misuse, 1500 mutated
  DS handshakes fed in random chunks.

Run once under ASan + UBSan on macOS (clang) and under ASan + UBSan + LeakSanitizer on Debian bookworm (gcc 12):
clean.

## Interop with a real SSL 3.0 client

`tools/interop.sh <WII_NWC_1_CERT.p12> [password]` builds (once, cached in `~/.cache/pokegiftplus`) the patched
OpenSSL 1.1.1w of the v1 Dockerfile's builder stage (same five patches, natively), builds `tlsprobe`, makes server
creds from **your** p12 in a private temporary directory (deleted on exit), and checks:

1. the chain (server + the p12's certificate, byte for byte as OpenSSL reads it), every field of the server
   certificate, its signature by the Wii key, and the same ASN.1 layout as `make-certs.sh` produces;
2. for RC4-SHA and RC4-MD5: `s_client -ssl3` handshake, chain shown as `CN=*.*.*` then the Wii certificate, an HTTP/1.0
   request in and a response out, our close_notify; then an echo round trip and the client killed without
   close_notify, which the server reports as clean;
3. a TLS 1.2 + RC4 client negotiated down to SSL 3.0, and clear errors for a TLS 1.0-only client and an SSL 3.0
   client without RC4.

`OPENSSL111=<binary>` and `TLSPROBE=<binary>` skip the builds. Never commit what it prints into files: nothing in
it is secret, but the creds it makes are, and they never leave the temporary directory.

`tlsprobe` alone: `import-p12`, `make-creds --p12 <file> --out <dir>`, `serve --chain --key [--port] [--mode echo|http]`.

## Still to prove on a DS (emulator harness, then hardware)

- The DS completes the handshake with Mbed TLS's ServerHello (it carries a 32-byte session id, as OpenSSL's did;
  WiiLink sends an empty one), and with the server certificate made here (same layout as the one that worked).
- Which suite the DS lists first (the server log says `SSLv3 RC4-MD5` or `RC4-SHA`): either works here.
- The DS reads the HTTP response and our close_notify, then closes TCP without close_notify, and the session ends
  clean (`failed() == false`).
- Gen 5 (Black 2 / White 2) as well as Gen 4: same SSL stack on the DS side, but worth one run each.
