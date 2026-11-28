# Manual test: T02 — LiDAR chip + UART driver

Machine-readable twin: `test/scenarios/lidar.test.yaml` (same steps, cannot be
executed on this plan — see "Environment constraints" in `PROGRESS.md`).

Status: **unverified** · Firmware: default (LiDAR) build · Last updated 2026-11-28

## Setup

1. `pio run` — the default build. If you last ran
   `PLATFORMIO_BUILD_FLAGS="-DRANGE_SENSOR_HCSR04" pio run`, this step is
   mandatory: that overwrites `firmware.bin` with the ultrasonic variant.
2. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
   `wokwi.toml` already points at `.pio/build/esp32-s3/firmware.bin` and loads
   `chips/tf-luna-sim.chip.wasm`, so `lidar1` appears with four sliders
   (`distance`, `strength`, `noise`, `fault`).
3. Keep the serial monitor visible. `[RANGE]` prints every 500 ms.

## Steps

Move one slider per row, in order, and wait for the line.

| # | Slider move | Expect on serial |
|---|---|---|
| 1 | — (boot) | `[BOOT] alarm v0.1 range test` |
| 2 | `distance` 200 | `[RANGE] cm=200 strength=1000 valid=true good=<n> bad=0` |
| 3 | `distance` 80 | `cm=80 strength=1000 valid=true` |
| 4 | `noise` 20 | `cm` jitters ~60-100 and `bad=` starts climbing (~10/s) |
| 5 | `noise` 0, then `distance` 80 | `cm=80 strength=1000 valid=true`, `bad=` stops climbing |
| 6 | `distance` 5 | `cm=5 strength=0 valid=false` |
| 7 | `fault` 1 | `[SENSOR] ok=false reason=sensor_fault` **once**, then `cm=0 strength=0 valid=false` |
| 8 | `distance` 200, then `fault` 0 | `cm=200 strength=1000 valid=true` again |
| 9 | `fault` 1 | a **second** `[SENSOR] ok=false reason=sensor_fault` |

What each row proves: 2-3 the live slider and frame decode; 4 bad-checksum
frames are dropped and counted, not fatal; 5 the counter freezes once the
corruption stops; 6 `strength = 0` below `TRIP_MIN_CM`; 7 the 500 ms silence
timeout; 8-9 the fault latch re-arms, so a healed sensor is reported healthy
and a second fault is still announced. Rows 8-9 are the ones most worth
watching — a permanently stuck latch passes every other row.

Also check: `good=` climbs by roughly 10 per `[RANGE]` line (100 Hz frames,
20 Hz samples, 2 Hz printing) and `[SENSOR]` never repeats while the fault
stays set.

## Result

Paste the serial output under a dated heading and set Status above to
`PASS`/`FAIL`. Record the outcome in `PROGRESS.md` too.

<!-- 2026-11-__: PASS/FAIL
```
<serial output>
```
-->
