# Real-DS acceptance test (2026-12-08)

First test of PokeGiftPlus on real hardware. Build under test: `main` at 1af0b00 (local), the macOS app in
`build/PokeGiftPlus.app`.

## Pass criteria (written before the test)

1. **FR Platinum** (`CPUF`) receives **Regigigas** (`180dpp.myg`): the wonder card is in the game, and the Live card
   shows every step ✓ through `download`.
2. **FR Black 2** (`IREF`) receives **Meloetta** (`G0129_meloetta_fr.bin`): the gift is in the game, and the Live card
   shows every step ✓.
3. If either fails, the Live card names the failing step. That counts as a useful result, not a pass: copy its
   summary line and the folder in step 7 below.

Passing both = the app is ready for others to try. Already proven in emulation: all 10 games, real SSL, Friend Codes.

## What you need

- The router as access point: **2.4 GHz, open (no password) or WEP**. It needs no internet.
- The Mac on that router's network (its Wi-Fi, or a cable), **and on nothing else** during the test (no second Wi-Fi
  or Ethernet), so the DS's DNS replies leave from the address it asked.
- Your DS (DS Lite or 2DS), the two cartridges.
- Black 2: if it has been online before, its **Friend Code** (Pal Pad / Carnet d'amis, your own card). If it never
  went online it shows none, and you need nothing.

## Steps

1. Turn the router on and join the Mac to it. Note the Mac's address there (System Settings → Wi-Fi → Details).
2. Open `Dev/PokeGiftPlus/build/PokeGiftPlus.app`. If macOS asks to accept incoming connections, allow it.
3. **Certificate**: drop `Dev/NDS-mystery-gift/WII_NWC_1_CERT.p12`, password empty.
4. **Events**: drop `~/Downloads/DLS1-Files-master/CPUF/180dpp.myg` and
   `~/Downloads/DLS1-Files-master/IRAO/G0129_meloetta_fr.bin`.
5. **Choose**: Platinum (French) → Regigigas; Black 2 (French) → Meloetta.
6. **Connect your DS**: check the address shown matches step 1 (Settings → network if not), that all five services
   say running, and type Black 2's Friend Code if it has one. On the DS, in the game's Nintendo WFC settings,
   connection 1: the router's network, Auto-obtain IP **yes**, Auto-obtain DNS **no**, Primary and Secondary DNS =
   the address shown. Then in the game: Mystery Gift → receive via Wi-Fi (Platinum: Cadeau Mystère → Recevoir par
   Wi-Fi; Black 2: Cadeau Mystère → Recevoir via Internet).
7. Watch **Live**. Whatever happens, tell me the result; the session log is in Settings → Open data folder →
   `sessions.jsonl`.

## If something goes wrong

| What you see | Most likely |
|---|---|
| No card at all in Live | The DS isn't using the Mac as DNS: check the DNS fields, or the Mac and DS aren't on the same network |
| The DS's connection test fails (error in the 5xxxx range) and no card appears | Wi-Fi itself: open/WEP and 2.4 GHz on the router; Gen 4 in DS mode can't use WPA |
| `conntest` ✓, `login` ✗ | Certificate: re-drop the p12 |
| Black 2 error 60000 | Friend Code missing or mistyped (Connect step) |
| "Aucun cadeau" / no gift | Nothing chosen for that game and language in Choose |
