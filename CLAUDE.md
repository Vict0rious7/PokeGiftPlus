# PokeGiftPlus — notes for Claude

Victor's NDS Mystery Gift server app (C++ / Qt 6, Mbed TLS): Gen 4 and Gen 5 games on a real DS. Build, test, layout and
headless mode: `README.md` (`./build-mac.sh --test`). Design contract: `docs/DESIGN.md`. Read this before changing anything.

## Code

- `Core/` (plain C++ where practical), `Form/`, tests in `Test/` (Qt Test, fixtures and vectors there).
  `clang-format -i` with the repo's `.clang-format` on every file you touch.
- **Never commit** game files, saves, certificates (`.p12`, `certs/`), event files (`.myg`, DLS1 `.bin`) or emulator
  builds. The app links to event sources; it never bundles or downloads events or certificates.
- Real hardware: `docs/HARDWARE-TEST.md`. Test on copies of saves only (`Pokemon/Roms & Saves/` are Victor's real saves).

## Links to other tools

Site page `/nds-mystery-gift/` (old v1 page; the PokeGiftPlus page is still to write). Before merging:
`Pokemon/Docs/MAP.md`, "If you change… check…" (protocol, ports and TLS → the emulator harness).

## UI and releases

- UI: the suite notes in `Pokemon/CLAUDE.md` ("Visual design"); `Form/Widgets.cpp` holds the theme fixes the other apps
  don't have yet.
- Release: `README.md` (set `VERSION`, push, tag `vX.Y.Z`; CI publishes). Tag and push only on Victor's word.
