# Manual test: T05 — card store + event log persistence

Machine-readable twin: `test/scenarios/persist.test.yaml` covers the part
that fits the two confirmed `wokwi-cli` step types (`set-control`,
`wait-serial`). The reboot/flood steps below need typing into the serial
monitor, which isn't one of those step types (and CLAUDE.md says not to
invent one), so this manual run is the only place they're exercised until
T08 fetches the real `serial-input`-equivalent syntax.

Status: **unverified** · Firmware: default (LiDAR) build, built with
`-DDEBUG_CMDS` (the `esp32-s3-debug` env — release `esp32-s3` no longer
defines it) · Last updated 2026-11-28

## Setup

1. `pio run -e esp32-s3-debug`.
2. **Point `wokwi.toml` at that build before starting the simulator**: change
   its `firmware` and `elf` lines to `.pio/build/esp32-s3-debug/firmware.bin`
   and `.pio/build/esp32-s3-debug/firmware.elf`, and revert both when you're
   done. `wokwi.toml` names exactly one build directory and it is the release
   one (`.pio/build/esp32-s3/`), which since the `DEBUG_CMDS` env split
   contains no debug commands at all — skip this step and the simulator boots
   the release binary with no warning, every `!` command below does nothing,
   and steps 4-11 look like a FAIL. (Permanent fix is owed; see Blockers in
   `PROGRESS.md`.)
3. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
4. Keep the serial monitor visible and focused — steps 4-11 require typing a
   line and pressing Enter in it.

## Steps

| # | Action | Expect on serial | What it proves |
|---|---|---|---|
| 1 | — (boot) | `[BOOT] alarm v0.1 ip=<ip>` then `[LOG] seq=0 t=.. type=boot src=system detail=<ip>` | boot is logged |
| 2 | Select blue card (Alice, uid 01020304), tap it | `[NFC] uid=01020304 result=ok`, `[LOG] seq=1 ... type=card_ok src=card detail=01020304`, `[STATE] DISARMED->EXIT_DELAY src=card`, `[LOG] seq=2 ... type=arm_start src=card` | seeded card loaded from `SEED_CARDS` by `CardStore` on first boot |
| 3 | Tap the blue card again | `[STATE] EXIT_DELAY->DISARMED src=card`, `[LOG] ... type=disarmed src=card` | disarm from EXIT_DELAY works and is logged |
| 4 | Type `!addcard CAFEBABE Guest` and press Enter | `[DEBUG] addcard uid=CAFEBABE ok=1`, `[LOG] ... type=card_added src=system detail=CAFEBABE` | `CardStore::add` works and is logged |
| 5 | Select an unlisted card (e.g. green), tap it, then type `!removecard CAFEBABE` | `[NFC] uid=<hex> result=denied` (unrelated to CAFEBABE); `[DEBUG] removecard uid=CAFEBABE ok=1` | `CardStore::remove` works (cross-checked separately from the unlisted-card tap, which just confirms deny still works) |
| 6 | Type `!addcard CAFEBABE Guest` again, then type `!reboot` | `[DEBUG] addcard ... ok=1`; on reboot: `[BOOT] alarm v0.1 ip=<ip>` reappears | the device actually restarts (`ESP.restart()`) |
| 7 | Type `!reboot`'s following boot, wait for it, then present the CAFEBABE card (if you still have the key fob/tag mapped — otherwise skip to step 8 and trust step 4's log) | n/a if skipped | — |
| 8 | Type `!clearlog` and press Enter | `[DEBUG] clearlog done` | log starts empty (`count=0`) so the flood math below lands on a round number |
| 9 | Type `!floodlog` and press Enter (takes a few seconds — 600 appends). If any `[LOG]` line other than the flood's own appeared since step 8 (a sensor fault, a card tap, a web request), repeat step 8 first — the expected 500 assumes the log was empty when the flood started | `[DEBUG] floodlog done count=500` | 600 appends over the 500 cap leave exactly 500 (`401 + ((0+600-501) mod 100) = 500`), oldest 100 dropped once |
| 10 | Type `!logstat` | `[DEBUG] logstat count=500` | count survives without a further reboot |
| 11 | Type `!reboot`, wait for `[BOOT]`, then type `!logstat` | `[DEBUG] logstat count=500` (same number as step 10) | the log file, not just the in-RAM counter, survived the reboot — this is the actual persistence proof (Wokwi erases flash only between separate simulation runs, not on `ESP.restart()`) |

## Result

Paste the serial output under a dated heading and set Status above to
`PASS`/`FAIL`. Record the outcome in `PROGRESS.md` too.

<!-- 2026-11-__: PASS/FAIL
```
<serial output>
```
-->
