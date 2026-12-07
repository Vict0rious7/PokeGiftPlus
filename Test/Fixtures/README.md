# Test fixtures

## `sessions/<gamecd>-<yyyymmdd>.json`

One recorded Mystery Gift session per file: the decrypted HTTP exchanges between the TLS terminator and the app,
captured by the emulator harness (`tools/emu/e2e.sh --fixture`) during a run that passed: the game received the
served card and the save holds it byte for byte. `gamecd` is the cartridge's own code (from the ROM header), which is
not always the `gamecd` the DS sends (see below).

The file is a JSON list, one item per HTTP request, in the order the DS sent them:

```json
{
  "t": 0.365,
  "request":  {"method": "POST", "path": "/ac",
               "headers": [["Host", "nas.nintendowifi.net"], ["User-Agent", "Nitro WiFi SDK/2.2"], ...],
               "body_b64": "<base64 of the raw request body>"},
  "response": {"status": 200, "reason": "OK",
               "headers": [["Content-Type", "text/plain;charset=ISO-8859-1"], ...],
               "body_b64": "<base64 of the raw response body>"}
}
```

- `t`: seconds since the first request of the session.
- Headers are kept in order, as `[name, value]` pairs, exactly as sent (including the DS's `HTTP_X_GAMECD`).
- Bodies are base64 of the raw bytes. NAS and DLS1 request bodies are `key=value&...` with each value in Nintendo's
  base64 variant (`+/=` written `.-*`).
- **Event files are never embedded.** A DLS1 `action=contents` response (or any `application/x-dsdl` body) is stored as
  `"body_sha1"` + `"body_size"` instead of `"body_b64"`. A replay test supplies its own event file and compares hashes.
- `response` is `null` if the app sent nothing back.
- Redacted request fields: `ingamesn` → `PLAYER`, `devname` → `DS` (UTF-16LE, re-encoded, `Content-Length` fixed).
  Everything else is as the emulated DS sent it; its MAC address, WFC user ID and password are the emulator's,
  not a real console's.

What the files do not hold: DNS queries, the GameSpy traffic of Gen 5 games (UDP 27900, TCP 29900; see
`docs/PROTOCOL-gen5-notes.md`), and the TLS layer. The run folder under `tools/emu/work/runs/` keeps the raw
`app.pcap` and `server.log` of each session.

Recorded so far (v1 server with the harness branch's fixes, emulated DS = melonDS DS built-in firmware):

| File | Game | `gamecd` in DLS1 requests (NAS gets the cartridge code) | Event |
|---|---|---|---|
| `IPGF-20261207.json` | SoulSilver FR | IPGF | 48 "La Forêt Jaune!" |
| `IPKF-20261208.json` | HeartGold FR | **IPGF** (`rhgamecd=IPKF`) | 52 "Un EVOLI de couleur différente!" |
| `ADAF-20261208.json` | Diamond FR | ADAF | 16 "Rencontrez SHAYMIN!" |
| `APAF-20261208.json` | Pearl FR | **ADAF** (`rhgamecd=APAF`) | 180 "REGIGIGAS est là!" |
| `CPUF-20261207.json` | Platinum FR | CPUF | 180 "REGIGIGAS est là!" |
| `CPUJ-20261208.json` | Platinum JP | CPUJ | 46 |
| `IRAF-20261208.json` | White FR | **IRAO** (`rhgamecd=IRAF`) | 32 "Victini le virtuose!" |
| `IRBF-20261208.json` | Black FR | **IRAO** (`rhgamecd=IRBF`) | 32 "Victini le virtuose!" |
| `IRDF-20261207.json` | White 2 FR | **IRAO** (`rhgamecd=IRDF`) | 129 "Meloetta, le Pokémon fabuleux!" |
| `IREF-20261207.json` | Black 2 FR | **IRAO** (`rhgamecd=IREF`) | 129 "Meloetta, le Pokémon fabuleux!" |
