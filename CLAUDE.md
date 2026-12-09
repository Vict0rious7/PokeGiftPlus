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

Site page `/pokegiftplus/` (the old v1 server keeps `/nds-mystery-gift/`). Before merging:
`Pokemon/Docs/MAP.md`, "If you change… check…" (protocol, ports and TLS → the emulator harness).

## UI and releases

- UI: the Poke*Plus look comes from the PokePlusUi submodule (`External/PokePlusUi`, pinned; spec
  `Pokemon/Docs/Design/DESIGN-SPEC.md`). Use its `Frame`, `PrimaryButton`, `Card`, `Pill`, `Details`, `note`… and
  `Palette::current()` / `okColor()`; no colours fixed in `Form/`. Something generic goes into PokePlusUi (push only on
  Victor's word), then the pin moves here. Look at every tab in light and dark: `POKEGIFTPLUS_SCREENSHOTS`.
- Release: `README.md` (set `VERSION`, push, tag `vX.Y.Z`; CI publishes). Tag and push only on Victor's word.
