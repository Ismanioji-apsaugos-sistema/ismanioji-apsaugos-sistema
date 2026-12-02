# Manual test: T04 — feedback + hardware integration (end to end)

Machine-readable twin: `test/scenarios/smoke.test.yaml` (same steps, cannot be
executed on this plan — see "Environment constraints" in `PROGRESS.md`).

Status: **PASS** (2026-12-02, VS Code Wokwi on Windows) · Firmware: default (LiDAR) build · Last updated 2026-12-02

## Setup

1. `pio run` — the default build (LiDAR variant; do not pass
   `-DRANGE_SENSOR_HCSR04`).
2. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
3. Keep the serial monitor visible.
4. On `rfid1` (the MFRC522 reader), find its card controls. T01 recorded six
   presets (blue=Alice=01020304, green, yellow, red=Bob=AABBCCDD, nfc tag,
   key fob — see "Seed card UIDs" in `PROGRESS.md`). This test uses the
   **blue card (Alice, uid 01020304)**: select it, then tap/present it (the
   exact control names in the simulator UI weren't recorded by T01 — look
   for something like a card picker plus a "present/scan" action).
5. On `lidar1`, use the `distance` slider.

## Steps

| # | Action | Expect on serial | What it proves |
|---|---|---|---|
| 1 | — (boot) | `[BOOT] alarm v0.1 ip=<ip>` | boot line matches spec 16 |
| 2 | Select blue card, tap it | `[NFC] uid=01020304 result=ok` then `[STATE] DISARMED->EXIT_DELAY src=card` | known card arms; OLED shows `ARMING 20s` counting down, ring fills amber, buzzer ticks 1/s |
| 3 | `distance` slider to 200, hold it | (nothing extra; ring fill keeps growing) | baseline capture is happening while EXIT_DELAY runs |
| 4 | Wait ~20 s | `[STATE] EXIT_DELAY->ARMED src=system baseline=200` | baseline median = held distance; ring goes to red "breathing", buzzer silent, one long chime plays at the transition |
| 5 | `distance` slider to 80 | `[STATE] ARMED->ENTRY_DELAY src=sensor d=80` | a >20cm/15% jump for 3 samples trips; ring flashes amber fast, buzzer rapid-beeps, OLED shows `ENTER CODE 5s` counting down |
| 6 | Wait ~5 s, do nothing | `[STATE] ENTRY_DELAY->ALARM src=system` | unanswered entry delay escalates; ring alternates red/blue halves at 5 Hz, buzzer sirens, OLED shows `!! ALARM !!` / `trig=80cm` |
| 7 | Tap the blue card again | `[NFC] uid=01020304 result=ok` then `[STATE] ALARM->DISARMED src=card` | valid card disarms from ALARM and silences the buzzer immediately; ring goes solid dim green, OLED shows `DISARMED` / ip / distance |
| 8 | Select an unlisted card (e.g. green or yellow), tap it | `[NFC] uid=<hex> result=denied` | unknown card is rejected: ring flashes red x2, two low beeps, OLED briefly shows `UNKNOWN CARD`, state does not change |

## Result

Paste the serial output under a dated heading and set Status above to
`PASS`/`FAIL`. Record the outcome in `PROGRESS.md` too.

<!-- 2026-11-__: PASS/FAIL
```
<serial output>
```
-->

### 2026-12-02: PASS
VS Code Wokwi extension on Windows 11, espressif32@8.0.0. All 8 rows matched.
Row 5 tripped at d=191 rather than 80: the trip fired while the slider was
still moving (baseline 247, threshold max(20, 15%) = 37 cm, 3 samples), which
is the specified behaviour. Rows 1-2 and boot lines omitted below for brevity.
```
[LOG] seq=3 t=25980 type=armed src=system detail=baseline=247
[STATE] ARMED->ENTRY_DELAY src=sensor d=191
[LOG] seq=4 t=177813 type=entry_delay src=sensor detail=d=191
[STATE] ENTRY_DELAY->ALARM src=system
[LOG] seq=5 t=182844 type=alarm src=system detail=
[NFC] uid=01020304 result=ok
[LOG] seq=6 t=215646 type=card_ok src=card detail=01020304
[STATE] ALARM->DISARMED src=card
[LOG] seq=7 t=215717 type=disarmed src=card detail=
[NFC] uid=11223344 result=denied
[LOG] seq=8 t=230625 type=card_denied src=card detail=11223344
```
Screenshots: docs/report-images/wokwi-*.jpg, serial-*.jpg.
