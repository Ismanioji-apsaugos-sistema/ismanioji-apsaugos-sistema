# Manual test: T08 — scenarios (A2-A6, A9, A11)

Machine-readable twins: `test/scenarios/arm-disarm.test.yaml`,
`intrusion.test.yaml`, `unknown-card.test.yaml`, `sensor-fault.test.yaml`
(same steps, cannot be executed on this plan — see "Environment constraints"
in PROGRESS.md). A9's card-learn + reboot half has no scenario twin at all:
tapping an unlisted card needs `rfid1`'s `card`/`tagPresent` controls and
`!reboot` needs the serial monitor's text input, neither of which
`test/api/test_api.py` (REST-only) can drive.

Status: **unverified** · Firmware: default (LiDAR) build (`pio run`) ·
Last updated 2026-11-28

## Setup

1. `pio run` — the default build.
2. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
3. Keep the serial monitor open throughout.

## Steps

| # | Action | Expect | What it proves |
|---|---|---|---|
| 1 | Tap card 0 (blue/Alice), then tap again before 20 s | `[STATE] DISARMED->EXIT_DELAY src=card` then `[STATE] EXIT_DELAY->DISARMED src=card` | A3: a second tap cancels EXIT_DELAY |
| 2 | Tap card 0, hold `lidar1` distance steady, wait out EXIT_DELAY | `[STATE] EXIT_DELAY->ARMED src=system baseline=<distance±2cm>` | A2: arm completes with the held baseline |
| 3 | While ARMED, move `lidar1` distance past the trip rule | `[STATE] ARMED->ENTRY_DELAY src=sensor d=<new distance>` | A4: a sustained move trips entry delay |
| 4 | Immediately tap card 0 | `[STATE] ENTRY_DELAY->DISARMED src=card`, buzzer silent | A5 (from ENTRY_DELAY) |
| 5 | Re-arm, trip again, let ENTRY_DELAY's 5 s run out, then tap card 0 | `[STATE] ENTRY_DELAY->ALARM src=system` then `[STATE] ALARM->DISARMED src=card`, buzzer silent | A5 (from ALARM) |
| 6 | Tap card 1 (green, unlisted) | `[NFC] uid=11223344 result=denied`, `[LOG] ... type=card_denied`, no `[STATE]` line | A6: unknown card rejected, no state change |
| 7 | While DISARMED, set `lidar1` `fault=1`, tap card 0, wait ~25 s | `[STATE] DISARMED->EXIT_DELAY src=card` then `[LOG] ... type=sensor_fault ... detail=exit_delay_refused` then `[STATE] EXIT_DELAY->DISARMED src=system` | A11: arming refused while faulted |
| 8 | Clear `fault=0`, arm for real, then set `fault=1` while ARMED | `[STATE] ARMED->ENTRY_DELAY src=sensor fault=true` then `[LOG] ... type=sensor_fault ... detail=armed_fault` | A11: a fault while armed forces entry delay |
| 9 | `curl -X POST localhost:8180/api/cards/learn -H "X-Token: <token>" -d '{"label":"Guest"}'` (disarmed), then tap an unlisted card (e.g. the nfc tag, uid 04112233) | serial shows `[NFC] uid=04112233 result=ok` then `[LOG] ... type=card_added src=web detail=04112233`; `GET /api/cards` lists it | A9: learn mode enrolls the next scan |
| 10 | Rebuild with `PLATFORMIO_BUILD_FLAGS="-DDEBUG_CMDS" pio run -e esp32-s3-debug` (see T05's manual test for why: `!reboot` is debug-only), restart the sim, type `!reboot` in the serial monitor, wait for `[BOOT]`, then tap the card from step 9 again | the card taps `result=ok` again after reboot | A9: the learned card survives a soft reboot |

## Result

Paste the serial output under a dated heading and set Status above to
`PASS`/`FAIL`. Record the outcome in `PROGRESS.md` too.

<!-- 2026-11-__: PASS/FAIL
```
<output>
```
-->
