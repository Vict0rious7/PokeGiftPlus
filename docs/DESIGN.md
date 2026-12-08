# PokeGiftPlus — design

Status: working contract (2026-12-07). Parallel sessions build against this file. Change it only in a commit of
its own and say so in the commit message.

## Goal

A desktop app for macOS, Windows and Linux, in the Poke*Plus suite (PokeFinderPlus, PokeTimerPlus), that lets a
player send a **chosen** Gen 4 or Gen 5 Mystery Gift event to their own DS over Wi-Fi:

1. download the app, open it (no Docker, no Python, no terminal);
2. give it their own `WII_NWC_1_CERT.p12` once (we never ship it; we link to how to get it);
3. drop in event files (we never ship them; we link to InternalLoss/DLS1-Files and projectpokemon/EventsGallery);
4. pick their game and the event;
5. follow the on-screen instructions (which IP to type as DNS, Wi-Fi requirements, menu path in the game);
6. receive the event, watching each step live; if something fails, the app says which step and what to check.

The app does everything the v1 Docker stack did (DNS, conntest, NAS, DLS1, SSLv3/RC4), in one process,
offline, with no network access other than serving the DS.

Out of scope: shipping or downloading events or certificates; 3DS games; Gen 3 or Gen 6+.

## Suite conventions (copy from PokeTimerPlus, `../PokeTimerPlus`)

- C++20, Qt 6.8+ Widgets, CMake ≥ 3.25 + Ninja, `build-mac.sh` (`--test`, `--clean`), GitHub Actions CI on
  Windows, Ubuntu, macOS (adapted from PokeTimerPlus `.github/workflows/ci.yaml`), releases as unsigned zips
  (Windows folder with VC runtime; macOS universal `.app`; Linux AppImage or tar.gz).
- Layout: `Core/` (no Qt where practical; **`Core/Tls` must be plain C++ with no Qt**), `Form/` (Qt Widgets),
  `Test/` (QtTest), `main.cpp`, `External/` (vendored third-party code, each with its licence under `LICENSES/`).
- Look: PokeFinderPlus look — Fusion, Auto / Dark / Light — exactly as PokeTimerPlus sets it up.
- Decimals with a dot whatever the locale; English UI, strings ready for translation (French welcome).
- GPL-3.0.

## Architecture

```
Core/
  Tls/      SSLv3 server (RC4-SHA, RC4-MD5), sans-IO; PKCS#12 import; server certificate generation  [mg-tls]
  Net/      DnsServer (UDP+TCP 53), HttpServer (80, HTTP/1.0), HttpsServer (443 = Net + Tls),
            Session tracker (groups requests per DS IP)                                              [mg-app]
  Wfc/      conntest, NAS /ac (login, SVCLOC) + /pr, DLS1 /download count/list/contents             [mg-app]
  Event/    game codes, event file parsing (.myg .pcd .wc4 .pgt .pgf .wc5, .zip),
            .pcd → .myg conversion, compatibility, library on disk                                   [mg-app]
Form/       MainWindow and dialogs                                                                   [mg-app]
Test/       QtTest; runs the language-neutral vectors in Test/Vectors/ (from the Python reference)   [mg-app]
main.cpp    GUI, or headless with --headless (for the emulator harness, a Raspberry Pi, CI)          [mg-app]
```

Reference implementation and protocol docs: `../NDS-mystery-gift` (Python v1 server; branch `v2-server` adds a
tested reference for game codes, DLS1 per gen, event formats, `docs/PROTOCOL.md`, `docs/EVENT-FORMATS.md`,
`tests/vectors/`). The emulator end-to-end harness lives there too (`tools/emu/`, branch `v2-harness`) and can
target any server by IP.

## Core/Tls API (contract between mg-tls and mg-app)

Plain C++20, no Qt, no exceptions across the API. Header `Core/Tls/Tls.hpp`, namespace `Tls`.

```cpp
namespace Tls {

using Bytes = std::vector<std::uint8_t>;

// The user's Wii certificate, imported once.
struct WiiCert {
    std::string certPem;   // NWC certificate
    std::string keyPem;    // NWC private key
    std::string subject;   // for display
    std::string notAfter;  // ISO date, for display
};
// Reads a PKCS#12 file (the Wii's uses legacy PBE: RC2-40 / 3DES with SHA-1). Password default "alpine".
std::optional<WiiCert> importPkcs12(const Bytes& p12, const std::string& password, std::string& error);
// Also accept the already-extracted pair (NWC.crt + NWC.key in PEM).
std::optional<WiiCert> importPem(const std::string& certPem, const std::string& keyPem, std::string& error);

// What the DS is shown: a fresh 1024-bit RSA key, CN=*.*.*, SHA-1, signed by the Wii cert, chain = server + NWC.
struct ServerCreds { std::string chainPem; std::string keyPem; };
std::optional<ServerCreds> makeServerCreds(const WiiCert& wii, std::string& error);

class ServerContext {                     // one per app; immutable after creation; thread-safe to share
public:
    static std::unique_ptr<ServerContext> create(const ServerCreds& creds, std::string& error);
};

class ServerSession {                     // one per TCP connection; not thread-safe; never blocks
public:
    explicit ServerSession(const ServerContext& ctx);
    bool feed(const std::uint8_t* data, std::size_t size);   // bytes read from the socket; false = fatal
    Bytes takeOutgoing();                                     // bytes to write to the socket now
    Bytes takePlaintext();                                    // decrypted application data received so far
    bool send(const std::uint8_t* data, std::size_t size);    // encrypt application data (then takeOutgoing)
    void close();                                             // queue nothing that waits for the DS: it never sends close_notify
    bool handshakeDone() const;
    bool failed() const;
    std::string error() const;                                // human sentence, e.g. "client offered no RC4 cipher"
    std::string cipherName() const;                           // "SSLv3 RC4-SHA"
};

}
```

## Network and permissions

| Port | Purpose |
|---|---|
| 53 udp+tcp | DNS |
| 80 tcp | conntest |
| 443 tcp | NAS + DLS1 over SSLv3 |
| 27900 udp | GameSpy availability check (Gen 5) |
| 29900 tcp | GameSpy presence login, GPCM (Gen 5) |

Where the services listen (the same rule for all five):

| OS | Listens on | Why |
|---|---|---|
| macOS | 0.0.0.0 (every network of the computer) | macOS lets a normal user open ports < 1024 only on the any-address; a specific IP gives "permission denied" (seen on macOS 15.5) |
| Linux | the chosen LAN interface's IP | not 0.0.0.0: avoids systemd-resolved (127.0.0.53:53) and others; 0.0.0.0 is tried only if the chosen IP is refused with "permission denied" |
| Windows | the chosen LAN interface's IP | same fallback to 0.0.0.0 on "permission denied" |

Whatever it listens on, the DS is told the chosen IP (DNS answers, the IP shown). A chosen IP that isn't on the
computer is reported even where the services would listen on 0.0.0.0. The window and headless output say where each
service listens.

- The app lists the machine's IPv4 interfaces and picks the default-route one; the user can change it. That IP is
  what the DS gets as DNS and what Nintendo domains resolve to.
- macOS 10.14+: no root needed for ports < 1024 **on the any-address only**. The firewall, when on, asks to allow
  incoming connections.
- Windows: the firewall asks on first start; port 53 can be taken by Internet Connection Sharing, port 80 by
  IIS/http.sys: detect "address in use" and say which service usually holds it.
- Linux: ports < 1024 need `cap_net_bind_service`. The app detects the failure and shows the one command to run
  (`setcap` on the binary, or `sysctl net.ipv4.ip_unprivileged_port_start=53`), with a Copy button.
- Every bind failure is shown in the UI in plain words; never a silent failure.

## Game codes and selection

The DS sends `gamecd`: first 3 chars = game, 4th = language.

| Prefix | Game | Gen | | 4th | Language |
|---|---|---|---|---|---|
| ADA | Diamond | 4 | | J | Japanese |
| APA | Pearl | 4 | | E | English (Americas) |
| CPU | Platinum | 4 | | P | English (Europe), Gen 4 |
| IPK | HeartGold | 4 | | O | English (international), Gen 5 |
| IPG | SoulSilver | 4 | | F D I S | French, German, Italian, Spanish |
| IRB | Black | 5 | | K | Korean |
| IRA | White | 5 | | | |
| IRE | Black 2 | 5 | | | |
| IRD | White 2 | 5 | | | |

Dumped and available for testing: ADAF APAF CPUF CPUJ IPKF IPGF IRBF IRAF IREF IRDF (+ EN ROMs without saves).

- One **armed** event per full game code. The UI's normal path is "pick your game, pick the event"; it may arm
  the same event for several codes.
- Nothing armed for a code → count 0, and the live view says "nothing chosen for Black (FR)".
- Unknown codes → count 0, logged. Never fall back to Gen 4.
- Only events compatible with the game can be chosen; otherwise the reason is shown.

## User flow (main window)

A single window, steps down the left (or tabs), each with a ✓ when done:

1. **Certificate** — explains what it is, a link to how to get it from your own Wii, a file picker / drop zone
   for the `.p12` (password field, default `alpine`), or NWC.crt + NWC.key. Shows subject and expiry once loaded.
   Stored in the app data folder.
2. **Events** — drop files / a folder / a .zip; links to the two sources; list with title, gen, games, content
   (species name as text, #1–649; no Nintendo/Pokémon artwork), card id; search and filter by game; delete.
3. **Choose** — pick game (and language) → pick a compatible event. Show what will be received.
4. **Connect your DS** — the IP to type as Primary and Secondary DNS, large and copyable; Wi-Fi needs (2.4 GHz,
   open or WEP for DS-mode games; Black 2 / White 2 on DSi/3DS may accept WPA2; no internet needed; access point
   options); where the DNS goes in Nintendo WFC settings; how to unlock Mystery Gift (DPPt, HGSS); the menu path
   per gen. A Start/Stop server switch with each service's state (DNS / HTTP / HTTPS: running, port in use, no
   permission).
5. **Live** — one card per DS session: timeline dns → conntest → login → svcloc → count → list → download with
   ✓/✗, the failing step highlighted with a plain hint (dns never seen → the DS isn't using this computer as DNS;
   conntest ok, login failed → certificate problem; count 0 → nothing chosen for that game), and a Copy button
   for a one-line summary for bug reports.

Settings: theme (Auto/Dark/Light), network interface, start server on launch, open data folder.

## Data folder

`QStandardPaths::AppDataLocation` (e.g. `~/Library/Application Support/PokeGiftPlus/PokeGiftPlus/`):

```
certs/wii.json        imported WiiCert (PEM inside; file mode 600)
certs/server.json     generated ServerCreds
events/<sha1>.<ext>   imported event files
library.json          parsed metadata cache
state.json            armed events per game code, settings
sessions.jsonl        one JSON line per DS session
```

## Headless mode

`PokeGiftPlus --headless --data <dir> --ip <x.x.x.x> [--p12 <file> [--password <pw>]] [--import <file>...]
[--arm <gamecd>=<file or sha1>...]` runs the servers with no window and logs one line per session step to stdout.
Used by the emulator harness (Linux container) and by CI.

## Quality bar

- A fresh install with an empty data folder opens, says what is missing, and nothing crashes.
- Every DS-facing handler records a session step; a failure always names the step.
- Unit tests pass on all three OSes in CI; the Tls tests include a handshake against a real SSLv3 client.
- The emulator harness delivers a chosen event to Gen 4 and Gen 5 games served by the headless app, and checks
  the save.
- Final acceptance on real hardware: FR Platinum and FR Black 2 cartridges (Victor).
