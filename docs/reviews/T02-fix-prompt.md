# Fix prompt: T02 (LiDAR custom chip and UART driver)

You are fixing review findings on task **T02** of the ESP32-S3 / Wokwi NFC security system. You have not seen the review. Everything you need is below. Read `docs/spec/14-lidar-chip.md` (12 lines) and `docs/spec/15-config.md` (10 lines) for context; do not open other spec files.

## Files you may edit — nothing else

- `chips/tf-luna-sim.chip.c`
- `chips/tf-luna-sim.chip.json`
- `src/range_sensor.h`
- `src/lidar_uart.h`
- `src/lidar_uart.cpp`
- `src/hcsr04.h`
- `src/hcsr04.cpp`
- `src/main.cpp`
- `test/scenarios/lidar.test.yaml`
- `PROGRESS.md`

**Do not change anything outside the listed files.** In particular `src/config.h`, `platformio.ini`, `diagram.json`, `wokwi.toml` and `docs/spec/*` are off limits — findings 8 and 9 below are resolved by writing a note in `PROGRESS.md`, not by editing those files.

## Context you need before starting

- `chips/wokwi-api.h` (gitignored, already on disk next to the chip source) is the **authoritative** Wokwi chip API reference. The docs pages `docs.wokwi.com/chips-api/timer` and `/timers` are 404. Trust the header over any doc page.
- The headless simulator **cannot be run in this project**: the free Wokwi plan has no CI token, so `wokwi-cli . --scenario ...` always returns `API Error: Unauthorized`. Do not retry it or hunt for a token. Write the scenario, lint it, then ask the user to run it in the VS Code Wokwi extension and paste the serial output.
- The chip is rebuilt with `wokwi-cli chip compile chips/tf-luna-sim.chip.c -o chips/tf-luna-sim.chip.wasm`.
- `src/main.cpp` is a throwaway T02 harness; it will be replaced in T04. Change it only where a finding says to.

## Findings to fix

### 1 (major) — `LidarUart::poll()` has no sample-rate limit

`src/lidar_uart.cpp:19`. `poll()` drains the UART and produces a fresh sample on essentially every call, i.e. at the chip's 100 Hz frame rate. `src/config.h` defines `SAMPLE_HZ 20`, and `Hcsr04` already rate-limits to 50 ms (`src/hcsr04.h:12`, comment "20 Hz, matches SAMPLE_HZ"). The two drivers behind one interface therefore differ 5× in sample rate, which will corrupt T03's `TRIP_SAMPLES=3` and `BASELINE_SAMPLES=20` counting.

Fix: gate only the *sample production* path to one sample per `1000 / SAMPLE_HZ` ms. Keep draining every available byte on every call so the UART RX buffer never overflows, and keep updating `last_frame_ms_`, `sensor_ok_` and the frame counters per frame. `#include "config.h"` and use `SAMPLE_HZ`; do not introduce a new literal. Use wraparound-safe unsigned `now - last` comparisons like the existing code.

**Acceptance:** `poll()` returns `true` at most once per 50 ms; a checksum-good frame arriving inside a closed window still refreshes `sensor_ok_` and clears the fault latch; `1000 / SAMPLE_HZ` (not `50`) appears in the source.

### 2 (major) — chip.json controls have no initial value

`chips/tf-luna-sim.chip.json`. No control carries `value`, and none carries `unit`. Spec 14 fixes the defaults as `distance` 200, `strength` 1000, `noise` 0, `fault` 0, and `attr_init` in `chips/tf-luna-sim.chip.c:113-116` passes exactly those. But it is unverified whether the simulator seeds a slider from the control block or from `attr_init`. If it is the control block, `strength` starts at `min` = 0, every reading is `valid=false`, and the scenario hangs on its first assertion.

Fix: resolve the question first — use the **`doc-fetcher` subagent** (never `WebFetch` in the main chat) on `https://docs.wokwi.com/chips-api/chip-json` with the exact question: "In the `controls` array, which field sets a range control's initial value, and is `unit` a supported field? Return one complete control object example." Then add an explicit `"value"` to all four controls matching the `attr_init` defaults, and add `"unit"` where the docs support it. Append a `PROGRESS.md` Decisions line recording the answer and its `path:line` evidence.

**Acceptance:** all four controls carry a `value` equal to the matching `attr_init` default; `PROGRESS.md` Decisions states which side owns the initial slider position, citing the doc.

### 3 (major) — bad-checksum drops are not observable or asserted

`test/scenarios/lidar.test.yaml:27-28` asserts `wait-serial: "strength=1000 valid=true"` twice. That substring already matches the *pre-noise* line `[RANGE] cm=80 strength=1000 valid=true`, so both steps pass on output produced before `set-control noise` even takes effect. Nothing anywhere prints `badFrames()` (`src/lidar_uart.h:28`), so the task's requirement "bad checksum frames are dropped" has no evidence at all.

Fix: extend the harness line in `src/main.cpp` to `[RANGE] cm=%u strength=%u valid=%s good=%u bad=%u` (keep the existing field names and order; append the two counters). Add the matching fields to the faulted-sensor branch (`good=`/`bad=` should still report the real counters there). `Hcsr04` has no counters — give it `badFrames()`/`goodFrames()` accessors returning its own counts, or guard the print, but keep both build paths compiling. Then rewrite the noise steps to assert `bad=0` before enabling noise and a specific non-zero `bad=` count after, keeping a `cm=` value in the asserted line so jitter is observable.

**Acceptance:** `[RANGE]` lines carry `good=`/`bad=`; the scenario asserts `bad=0` before `set-control noise` and a non-zero `bad=` after; the assertions can no longer be satisfied by pre-`set-control` output.

### 4 (major) — `takeFaultEvent()` is missing from the `RangeSensor` interface

`src/range_sensor.h`. `sensorOk()` was added to the interface but `takeFaultEvent()` exists only on the concrete classes, with an identical body duplicated in `src/lidar_uart.cpp:66` and `src/hcsr04.cpp:54`. `src/main.cpp:45` compiles only because `range` is declared as the concrete type. T03/T04 use `RangeSensor&` and would silently lose `sensor_fault`, which spec 14 makes safety-relevant (arming refused; ARMED → ENTRY_DELAY).

Fix: add `virtual bool takeFaultEvent() { return false; }` next to `sensorOk()` in `range_sensor.h`, and mark both concrete `sensorOk()` and `takeFaultEvent()` declarations `override`. Keep the three spec-13 members (`begin`, `poll`, destructor) unchanged. Append a `PROGRESS.md` Decisions line extending the existing `sensorOk()` entry to cover this second additive member and why.

**Acceptance:** a `RangeSensor*` can reach both `sensorOk()` and `takeFaultEvent()`; both builds in "Commands" below pass; `PROGRESS.md` Decisions names both additive members.

### 5 (minor) — scenario never tests fault recovery

`test/scenarios/lidar.test.yaml:46-47` sets `fault` to 1 and stops. The re-arm path (`fault_logged_ = false` at `src/lidar_uart.cpp:49`) and the return to `sensor_ok=true` never execute, so a permanently stuck fault latch would pass.

Fix: append steps — `set-control fault 0`; wait for a line showing the sensor alive again at an in-range distance (set `distance` back to 200 first so you can assert `valid=true`); then `set-control fault 1` again and wait for a **second** `[SENSOR] ok=false reason=sensor_fault`.

**Acceptance:** the scenario contains two `fault`→1 transitions and asserts a `[SENSOR]` line after each, with a `valid=true` line in between.

### 6 (minor) — `fault_pending_` is not cleared on recovery

`src/lidar_uart.cpp:48-49` resets `fault_logged_` on a checksum-good frame but leaves `fault_pending_` latched. Harmless in today's `main.cpp` (which reads it every loop), but once T04 reads it from a slower or separate task, an already-healed fault is still reported and arming is refused.

Fix: clear `fault_pending_ = false` alongside `fault_logged_ = false` on a good frame. Apply the same change to `src/hcsr04.cpp` so the two drivers behave identically.

**Acceptance:** in both drivers, a good frame/echo clears both the latch and the pending event.

### 7 (minor) — `calloc` result unchecked

`chips/tf-luna-sim.chip.c:110`: `chip->rng = ...` dereferences the `calloc` result on the next line. A failed allocation traps in WASM with no diagnostic.

Fix: `if (!chip) return;` immediately after the `calloc`.

**Acceptance:** `chip_init` returns early on allocation failure.

### 8 (minor) — serial lines not covered by the serial spec

`src/main.cpp:46` prints `[SENSOR] ok=false reason=sensor_fault` and `:37` prints `[BOOT] alarm v0.1 range test`. Neither form exists in `docs/spec/16-serial.md`, which the project rules require serial output to match exactly. `main.cpp` is throwaway, so **do not restructure it** — and the spec file is off limits.

Fix: append a `PROGRESS.md` Decisions line proposing the exact lines owed to spec 16 — `[SENSOR] ok=<bool> reason=<id>` and the `[BOOT] alarm v0.1 ip=<ip>` form — and note that this is owed before T04 makes `main.cpp` permanent.

**Acceptance:** `PROGRESS.md` Decisions contains the two proposed line formats verbatim and the "owed before T04" note.

### 9 (minor) — pin macros live in driver headers instead of `config.h`

`src/lidar_uart.h:8-9` and `src/hcsr04.h:10-11` define GPIO numbers that spec 13 assigns to `config.h` (`nfc_reader.h:30` already does the same). With assignments spread over four files, nothing catches a pin collision. `config.h` is **outside the files you may edit**, so do not move them.

Fix: add a `PROGRESS.md` Blockers line listing the four files that currently hold pin numbers and the pins in play (4, 5, 6, 7, 9, 10, 11, 12, 13, 15, 16, 17, 18), stating that consolidation into `config.h` is owed to the task that owns `config.h`.

**Acceptance:** `PROGRESS.md` Blockers names all four files and the owed consolidation.

### 10 (minor) — `Hcsr04` hardcodes the validity window

`src/hcsr04.cpp:39`: `out.valid = out.cm >= 20 && out.cm <= 400`. `config.h` already defines `TRIP_MIN_CM 20`. If that constant is tuned, the HC-SR04 path keeps the old threshold and the two sensors disagree on "valid".

Fix: `#include "config.h"` in `src/hcsr04.cpp` (or `hcsr04.h`) and use `TRIP_MIN_CM`; add a named `HCSR04_MAX_CM 400` next to the other HC-SR04 constants in `src/hcsr04.h` and use it for the ceiling.

**Acceptance:** no bare `20` or `400` remains in that expression.

### Not to fix

Two further minor findings are deliberately **left as-is**; do not act on them:
- the `distance` slider `max` of 900 vs spec 14's 0-800 (intentional — it is the only way to reach the ">800 is invalid" path from the UI), beyond optionally noting in `PROGRESS.md` that spec 14 should read `0-900`;
- `noise > 0` also garbling every 10th checksum (`chips/tf-luna-sim.chip.c:89`). Splitting it into a separate `garble` attribute is the right design but would churn the scenario again; log it in `PROGRESS.md` Blockers as owed before T03/T04 use `noise` for debounce testing.

## Commands to run

```
wokwi-cli chip compile chips/tf-luna-sim.chip.c -o chips/tf-luna-sim.chip.wasm
pio run 2>&1 | tail -40
PLATFORMIO_BUILD_FLAGS="-DRANGE_SENSOR_HCSR04" pio run 2>&1 | tail -40
wokwi-cli lint
```

All four must pass. The second build is what proves finding 4 did not break the fallback driver. `wokwi-cli lint` should report only the two pre-existing `unsupported-part` infos for `esp` and `rfid1`.

Do **not** run `wokwi-cli . --scenario ...` — it returns `API Error: Unauthorized` on this plan. Instead, after the builds pass, ask the user to run the simulation in the VS Code Wokwi extension and paste the serial output so the new `good=`/`bad=` assertions and the recovery steps can be confirmed. Record the outcome in `PROGRESS.md`.

## When done

Update the `PROGRESS.md` T02 row (status, date, commit) and add a short handoff note covering what changed. Then one commit:

```
T02-fix: <summary>
```

Do not `git push`. Do not commit `.pio/`, `.wokwi/` or `*.wasm`.
