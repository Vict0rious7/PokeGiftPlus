<p align="center"><img src="Form/Images/Icon/pokegiftplus_256x256.png" width="128" alt="PokeGiftPlus logo"></p>

# PokeGiftPlus

**Send a chosen Gen 4 or Gen 5 Pokémon Mystery Gift event to your own DS over Wi-Fi, from one app: no Docker, no Python, no terminal.** Made by Vict0rious7, with the look of [PokeFinderPlus](https://github.com/Vict0rious7/PokeFinderPlus) and [PokeTimerPlus](https://github.com/Vict0rious7/PokeTimerPlus). Work in progress; report bugs in [the issues](https://github.com/Vict0rious7/PokeGiftPlus/issues).

## What it does

Nintendo's Wi-Fi servers are gone. PokeGiftPlus plays them on your computer, on your own network, for your own DS:

- **DNS**: your DS asks this computer where Nintendo's servers are, and is told "here".
- **Connection test, login and gift download** (conntest, NAS, DLS1), including the DS's old encryption (SSLv3 with RC4), signed with **your own Wii's certificate**.
- **GameSpy for Black, White, Black 2 and White 2**: the online check (UDP 27900) and the profile login (TCP 29900) these games do before Mystery Gift.
- **You choose the event per game and language.** Platinum (French) gets the event you chose for Platinum (French), and nothing else; a game you chose nothing for gets nothing.
- **You watch each step live**: DNS → connection test → login → find server → gift count → gift list → download, with ✓/✗. When something fails, the app says which step and what to check, and copies a one-line summary for a bug report.

Games: Diamond, Pearl, Platinum, HeartGold, SoulSilver, Black, White, Black 2, White 2, every language.
Event files: `.myg`, `.pcd`, `.wc4` (Gen 4), `.pgf`, `.wc5`, `.bin` / `.wc5full` (Gen 5), and `.zip` packs or whole folders of them. A `.pcd` is converted to the `.myg` the DS downloads; a `.pgf` to the 720-byte file Gen 5 games download.

**You bring two things the app never ships or downloads:** your Wii's certificate (`WII_NWC_1_CERT.p12`), and the event files ([InternalLoss/DLS1-Files](https://github.com/InternalLoss/DLS1-Files), [Project Pokémon Events Gallery](https://github.com/projectpokemon/EventsGallery)).

## Download

Get the latest version on the [Releases page](https://github.com/Vict0rious7/PokeGiftPlus/releases/latest), under **Assets**:

- **Windows 10 / 11 (64-bit):** `PokeGiftPlus-windows.zip`. Unzip it, open the `PokeGiftPlus` folder, run `PokeGiftPlus.exe`. The app isn't signed, so Windows may show "Windows protected your PC": click **More info → Run anyway**. When Windows Defender Firewall asks, **allow it on private networks** (the DS must reach it). Nothing to install; the Visual C++ runtime is included.
- **macOS (Intel or Apple Silicon):** `PokeGiftPlus-macos.zip`. Unzip, move `PokeGiftPlus.app` to Applications and open it. The app isn't notarised, so the first time macOS says it can't be opened (on macOS 15, right-click → Open no longer gets past this): click **Done**, then open **System Settings → Privacy & Security**, scroll down to the message about PokeGiftPlus and click **Open Anyway**, confirm with your password, then **Open**. Only needed once. If the Mac's firewall is on, macOS asks whether PokeGiftPlus may **accept incoming network connections**: click **Allow** (the DS connects to it).
- **Linux (x86-64):** `PokeGiftPlus-linux-x86_64.AppImage`. `chmod +x` it and run it.

## How to use

The first time, the app asks for one thing: **your Wii certificate** (how to get it: [flewkey's write-up](https://flewkey.com/blog/2020-07-12-nds-constraint.html), [KaeruTeam/nds-constraint](https://github.com/KaeruTeam/nds-constraint)). Drop your `WII_NWC_1_CERT.p12` (password: leave empty for the usual `alpine`), or `NWC.crt` + `NWC.key`. The app shows its subject and expiry date and makes its own server certificate from it. You can change it later in **Settings**.

Then the window has three tabs, each with a title, one line saying what it's for and a **Guide ↗** link to the [PokeGiftPlus page](https://vict0rious7.github.io/pokegiftplus/). When something blocks the DS and its place is another tab, a card at the top says so, with a button to that tab; the status bar says where everything stands, with **Settings…** at its right end (also ⌘, on a Mac, Ctrl+, elsewhere).

1. **Gifts**: import event files (buttons, or drop files, a folder or a `.zip` anywhere in the window; drop the whole DLS1-Files folder so each event's language is known). Each one is checked: title, generation, games, content, card number; files the DS can't receive are refused with the reason. Then pick your game, its language and an event (the dropdown lists only the events meant for that game and language: the language comes from the game-code folder it was imported from, e.g. `ADAD` = German Diamond, or from the file for Gen 5) and press **Activate event**. **One event is active at a time**: the server offers it to that game and language only, every other game gets nothing. The button shows "✓ Active" while the picked game, language and event are the active ones; press it again, or **Stop**, to offer nothing. **Event library…** lists everything you imported, with filters and Delete.
2. **DS setup**: the address to type as **Primary and Secondary DNS** on the DS, in big, with a Copy button and the DS's 3-digits-per-group form; the server on one line (each service's state under **Details**, shown by itself when one isn't running). **Friend Codes** (under its **Details**): only for a Black/White/Black 2/White 2 save that has been online before (Nintendo, Wiimmfi…), type the Friend Code the game shows in its Pal Pad, or the game stops with error 60000. Under the last **Details**: the Wi-Fi the DS needs (2.4 GHz, open or WEP for DS-mode games; no internet needed), where the DNS goes in the Nintendo WFC settings, how to unlock Mystery Gift (Diamond, Pearl, Platinum) and the menu path in each game.
3. **Live**: opens by itself when a DS connects. One card per DS connection, with each step and a hint under the one that failed. The connection test in the DS's Nintendo WFC settings shows as its own green card.

A save registered on another console: the game itself says its user info doesn't match and offers to update it, which erases its Pal Pad friends. No server can avoid that message; back up the save first if the friends matter.

**Settings**: theme (Automatic / Dark / Light), which network to use when the computer is on several, the Wii certificate, start the server when the app opens, open the data folder.

### Per system

- Ports used: 53 (UDP + TCP), 80, 443, and for Gen 5 27900 (UDP) and 29900 (TCP).
- **macOS**: no admin rights needed: macOS lets a normal user open ports below 1024 only on "every network" (0.0.0.0), not on one network's address, so on a Mac the services listen on every network of the computer (the DS is still told the chosen network's address; the Connect step shows where each service listens). Allow incoming connections if the firewall asks. Docker Desktop or Internet Sharing can hold port 53 or 80: the app says which port is taken.
- **Windows**: allow PokeGiftPlus on private networks when the firewall asks. The services listen on the chosen network's address (on every network if Windows refuses that address). Port 53 is often held by Internet Connection Sharing (Mobile Hotspot), port 80 by IIS or another program using http.sys, and Hyper-V, WSL or Docker can reserve port ranges: the app says so, with the command that lists reserved ports.
- **Linux**: the services listen on the chosen network's address. Ports below 1024 need a permission. The app shows the one command to run, with a Copy button: `sudo setcap 'cap_net_bind_service=+ep' <PokeGiftPlus>` for a built binary, or `sudo sysctl -w net.ipv4.ip_unprivileged_port_start=53` for the AppImage (until reboot). The servers bind to the chosen network's address only, so systemd-resolved on 127.0.0.53 is no problem.

Data folder (certificate, events, choices, a log of DS sessions): `~/Library/Application Support/PokeGiftPlus/PokeGiftPlus/` on macOS, `%APPDATA%\PokeGiftPlus\PokeGiftPlus\` on Windows, `~/.local/share/PokeGiftPlus/PokeGiftPlus/` on Linux. **Settings → Open data folder** opens it.

## Headless mode

For a Raspberry Pi, a server, the emulator test harness or CI: no window, one line on stdout per DS step.

```sh
PokeGiftPlus --headless --data ./data --ip 192.168.1.20 \
    --p12 WII_NWC_1_CERT.p12 --import events/ --arm CPUF=events/mew.pcd --arm IREF=<sha1>
```

`--password` (default `alpine`), `--import`, `--arm CODE=<file or sha1>` and `--friend-code GAME=<12 digits>` (GAME = IRB, IRA, IRE, IRD or a full code) can be repeated; `--dns-port`, `--http-port`, `--https-port`, `--gs-avail-port`, `--gpcm-port` change the ports (53, 80, 443, 27900, 29900). Output lines start with `import`, `armed`, `friend-code`, `service`, `ready`, `step` (time, DS address, game code, step, ok/fail, detail; steps are dns, conntest, gs-avail, login, gs-login, svcloc, profile, count, list, download) and `session` (when a DS session ends, with its result). Ctrl+C stops it. On macOS the binary is `PokeGiftPlus.app/Contents/MacOS/PokeGiftPlus`.

`Tools/e2e_client.py` plays a DS against it over plain HTTP (DNS, conntest, NAS, DLS1 count → list → contents; for Gen 5 also the GameSpy check and login, as the emulator harness saw the games do it) and checks the bytes that come back.

## Build on a Mac

With [Homebrew](https://brew.sh) installed, from this folder:

```sh
./build-mac.sh           # installs Qt, CMake and Ninja if missing, builds, opens PokeGiftPlus.app
./build-mac.sh --test    # same, and runs the tests first
./build-mac.sh --clean   # start again from an empty build folder
```

PokePlusUi is a git submodule: clone with `git clone --recursive`, or run `git submodule update --init` in a clone you already have.

Windows and Linux: Qt 6.8 or newer, CMake and Ninja, then `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` and `cmake --build build` (add `-DTEST=ON` for the tests). The CI workflow in `.github/workflows/ci.yaml` does exactly this on all three systems, packages each one and starts the package once.

To publish a release: set `VERSION` in `CMakeLists.txt`, push, then push a tag `vX.Y.Z` with the same number (`vX.Y.Z-beta.1` makes a pre-release).

## Code layout (same as PokeFinder)

- `Core/` (plain C++ where practical)
  - `Event/`: game codes, event file parsing (`.myg .pcd .wc4 .pgf .wc5 .wc5full/.bin`, `.zip`), Gen 4 / Gen 5 text, species names #1–649, `.pcd` → `.myg` and `.pgf` → 720-byte conversions, compatibility; `Library` keeps the files and choices in the data folder (Qt Core).
  - `Wfc/`: the DS-facing protocol as pure functions: Nintendo's base64 forms, conntest, NAS `/ac` (acctcreate, login with challenge, SVCLOC) and `/pr`, DLS1 count / list / contents (one event per exact game code, picked by `rhgamecd`), and `GameSpy` (online check, GPCM login, Friend Codes).
  - `Net/`: DNS (UDP + TCP, with the DS's root query), HTTP/1.0 on 80, HTTPS on 443 through `Core/Tls`, GameSpy on 27900/29900, GameSpy profile ids (`profiles.json`), DS sessions, bind errors in plain words, network interfaces (Qt Network).
  - `Tls/`: SSLv3 RC4 server, PKCS#12 import, server certificate (plain C++, no Qt). Until it's in the tree, `Core/TlsStub/` stands in: same header, HTTPS refuses with a reason.
- `Form/`: the window (Qt Widgets), on [PokePlusUi](https://github.com/Vict0rious7/PokePlusUi): the Poke*Plus frame, Ember palette, Automatic / Dark / Light.
- `External/`: Mbed TLS (vendored) and PokePlusUi (git submodule, pinned).
- `Test/`: Qt Test suite. `Test/Vectors/` holds language-neutral vectors from the Python reference server (synthetic events only), what the v1 server answered byte for byte (`v1_gen4.json`, `Tools/v1_golden.py`) and zips (`Tools/zip_vector.py`). `Test/Fixtures/sessions/` holds 10 DS sessions recorded by the emulator harness (every game received its gift), replayed against the app; with `POKEGIFTPLUS_TEST_EVENTS=<folder of the events used>` the served files are compared byte for byte.
- `Tools/`: icon (`make_icon.py`), the Gen 4 character table generator, the scripted DS client.

## Development aids

`POKEGIFTPLUS_DATA=<dir>` uses another data folder; `POKEGIFTPLUS_PORTS=5353,8080,8443[,27901,29901]` other ports; `POKEGIFTPLUS_SCREENSHOT=<png>` saves the window and quits; `POKEGIFTPLUS_SCREENSHOTS=<folder>` saves every step in light and dark and quits (with `QT_QPA_PLATFORM=offscreen`, no screen needed); `POKEGIFTPLUS_DEMO_SESSIONS=1` adds sample DS sessions to the Live step.

## Licence and credits

GPL-3.0 (see `LICENSE`), like PokeFinderPlus.

- Protocol: what the author's v1 Docker server did on real hardware (Gen 4, March 2026), what the emulator harness observed with all nine games (Gen 5 GameSpy login, `rhgamecd`, Gen 5 list lines), and [AltWFC's dwc_network_server_emulator](https://github.com/barronwaffles/dwc_network_server_emulator) for DLS1 and GameSpy.
- Friend Code checksum: [Tockdom wiki](https://wiki.tockdom.com/wiki/Friend_Code).
- File formats and the Gen 4 character table: [PKHeX](https://github.com/kwsch/PKHeX) (GPL-3.0); `.pcd` → `.myg` and `.pgf` → DLS1 file: [MysteryGiftConvert](https://github.com/AdmiralCurtiss/MysteryGiftConvert) (MIT).
- Why a Wii certificate works for the DS, and where it comes from: [flewkey's nds-constrain't write-up](https://flewkey.com/blog/2020-07-12-nds-constraint.html) and [KaeruTeam/nds-constraint](https://github.com/KaeruTeam/nds-constraint).
- The inflate in `Core/Event/Zip.cpp` follows the structure of Mark Adler's `puff.c` (zlib licence).
- No Nintendo or Pokémon artwork: species are shown by name only, and the icon is an original gift box.
