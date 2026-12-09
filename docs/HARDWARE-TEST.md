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

## Results (2026-12-08, evening)

Both pass criteria met on a real DS, router as open 2.4 GHz AP, Mac at 192.168.1.31, `main` at 6bda200.

1. **FR Platinum: PASS.** Session 2 at 23:15, `dns ✓ · conntest ✓ · login ✓ · svcloc ✓ · count ✓ · list ✓ · download ✓`,
   Regigigas received in game.
2. **FR Black 2: PASS.** Session 3 at 23:35, `dns ✓ · conntest ✓ · gs-avail ✓ · login ✓ · gs-login ✓ · svcloc ✓ · list ✓
   · download ✓`, Meloetta received in game.

Found along the way:

- **False alarm from the DS's own connection test.** The WFC settings test does DNS + conntest and stops, with no game
  code. The app showed it as "Unknown game · Stopped responding" with Login ✗ and a certificate message (session 1).
  It should show as a passed connection test.
- **Black 2 save registered on another console.** Before any network traffic the game says the user info of this
  console and card don't match, and offers to update it, erasing the Pal Pad friends and the "Rencontre" data. No
  server can avoid this; it belongs in the player guide. Victor confirmed on the real cart (backup dumped
  2026-12-07, to be restored); the update happened on the DS (no `acctcreate` reached the app), then a normal login
  with a new GameSpy profile.
- UX notes from Victor: importing events feels like too many steps (to be looked at with him); the "Same event for
  every language of <game>" checkbox label doesn't say what it does (it arms the event for all language versions).
  Addressed 2026-12-09: tabs (Gifts / DS setup / Live), click-to-choose, events by language, a button for every
  language; the steps below are from the old layout (Choose and Connect are now the Gifts and DS setup tabs).
