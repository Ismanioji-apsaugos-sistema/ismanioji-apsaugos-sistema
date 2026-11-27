# Progress tracker

Update after every task or review. Keep entries short. Status: `todo` | `doing` | `built` (awaiting review) | `reviewed` | `fixing` | `done` | `blocked`.

| ID | Task | Model / effort | Review | Status | Commit | Date |
|---|---|---|---|---|---|---|
| T00 | Env + base project + web smoke test | sonnet / medium | none | done | d360253 | 2026-11-27 |
| T01 | Peripheral bring-up + card UIDs | sonnet / medium | none | done | af34c0a | 2026-11-27 |
| T02 | LiDAR chip + UART driver | opus / high | full | built | dfe1437 | 2026-11-28 |
| T03 | State machine + host tests | sonnet / high | full | todo | | |
| T04 | Feedback + hardware integration (no web) | sonnet / medium | lite | todo | | |
| T05 | Card store + event log | sonnet / medium | lite | todo | | |
| T06 | Web API, auth, SSE | sonnet / high | full | todo | | |
| T07 | Web UI page | sonnet / medium | none | todo | | |
| T08 | Scenarios + REST tests | sonnet / medium | lite | todo | | |
| T09 | Hardening + README | sonnet / low | none | todo | | |
| FINAL | Whole-project acceptance review | opus / high | n/a | todo | | |

## Environment constraints (permanent — do not retry)
- **Wokwi: free plan, VS Code simulator only.** There is NO `wok_...` CI token, so `wokwi-cli . --scenario ...` (headless sim) always fails with `API Error: Unauthorized`. `WOKWI_CLI_TOKEN` in `.envrc.local` is the VS Code extension's simulator license and cannot authorise the Simulation API.
- Works offline / without a CI token: `pio run`, `pio test -e native`, `wokwi-cli lint`, `wokwi-cli chip compile`, and scenario YAML *validation* (the CLI validates steps before it connects, so a syntax check is still possible).
- **Any check that needs a running simulation is the user's to do**, in the VS Code Wokwi simulator: start the sim, drive the controls/cards by hand, read the serial monitor. Write such scenarios anyway (they are the spec for T08 and for a future paid run) but mark them unverified, and ask the user for the serial output instead of trying to run them.

## Smoke test result (T00)
`PASS`. User confirmed the simulated ESP32-S3 serves HTTP at localhost:8180 and the LED toggle worked (tested in VS Code Wokwi Simulator against the free license). The base example used a synchronous `WebServer`, not `ESPAsyncWebServer` (async failed for the user, so `src/main.cpp` uses `WebServer.h`, matching what's actually in `wokwi/esp32-async-web-server-example`'s `src/simple_server.ino` despite the repo's name).

## Seed card UIDs (from T01)
| Wokwi card | UID | Label |
|---|---|---|
| blue | 01020304 | Alice |
| green | 11223344 | |
| yellow | 55667788 | |
| red | AABBCCDD | Bob |
| nfc tag | 04112233 | |
| key fob | C0FFEE99 | |

## Decisions (append only, newest last)
- 2026-11-27: Only ONE custom chip (`tf-luna-sim`). NFC (MFRC522), OLED, NeoPixel ring and buzzer are native Wokwi parts. Do not write PN532 or other custom chips unless a native part proves insufficient. Revisit after T02: if the chip workflow was smooth, a second chip is cheap.
- 2026-11-27: `wokwi-neopixel-ring` (the type name in spec/docs) does not exist in `wokwi-cli lint`; the real part type is `wokwi-led-ring` (pins GND/VCC/DIN/DOUT, attr `pixels`). Used that in `diagram.json`.
- 2026-11-28 (T02): TF-Luna frame format confirmed against the Benewake manual via web search — `0x59 0x59 Dist_L Dist_H Amp_L Amp_H Temp_L Temp_H Chk`, little-endian, checksum = low byte of the sum of bytes 0-7, 115200 8N1, 100 Hz. Matches spec 14, no deviation. (The real part also forces distance to -1 when Amp < 100; we keep spec 14's rule of `strength = 0` outside 20-800 cm instead.)
- 2026-11-28 (T02): `docs.wokwi.com/chips-api/timer` and `/timers` both 404. API signatures were taken first-hand from `chips/wokwi-api.h`, which `wokwi-cli chip compile` downloads: `timer_init(const timer_config_t*)`, `timer_start(timer, micros, repeat)`, `uart_write(uart, buf, count)`, and `write_done` returns **void** (the docs page says `uint8_t` — the header wins).
- 2026-11-28 (T02): `distance` slider max is 900, not spec 14's 800, so the ">800 cm is invalid" path is reachable from the UI. `noise > 0` also corrupts the checksum of every 10th frame — spec 14 only describes jitter, but T02's "bad checksum frames are dropped" check needs a way to produce one.
- 2026-11-28 (T02): `RangeSensor` gained `virtual bool sensorOk() const { return true; }`. Spec 13 calls the interface fixed, so the three spec'd members are unchanged and the addition has a default body; spec 14 still needs the driver to report `sensor_ok`.
- 2026-11-27: `wokwi-cli` headless sim needs a separate CI token (`wok_...` from wokwi.com/dashboard/ci), distinct from the VS Code extension's free simulator license — the first token the user supplied was the VS Code license string and got `API Error: Unauthorized`. Added `.envrc`/`.envrc.local` (direnv) so `WOKWI_CLI_TOKEN` loads automatically; `.envrc.local` is gitignored, never committed. Outside `touches:` for T01 but done at explicit user request. UIDs for this task were read by the user directly in the VS Code Wokwi simulator instead of via `wokwi-cli`.
- 

## Blockers / open questions
- 2026-11-28 (T02): `test/scenarios/lidar.test.yaml` cannot be run here — `wokwi-cli . --scenario ...` dies with `API Error: Unauthorized` because `WOKWI_CLI_TOKEN` in `.envrc.local` is the 499-char VS Code license, not a `wok_...` CI token (free plan has no CI token). The scenario's step keys *are* validated locally (the CLI validates YAML before connecting: `set-control` takes `part-id` / `name` / `value`), but the asserted serial lines are unverified. Verification path on the free plan: run the sim in the VS Code Wokwi extension and watch the serial monitor.

## Review log
| Review | Verdict | Findings (blocker/major/minor) | Fix status |
|---|---|---|---|

## Handoff notes (newest last, 3 lines each)
- T00 (2026-11-27): `src/main.cpp` serves a 2-LED toggle page via synchronous `WebServer` (not Async — Wokwi's example repo's actual sketch is sync despite its name/lib_deps, and async failed in the user's test). LEDs are on GPIO 2/3 to stay clear of pins T01's full diagram needs (4/5 OLED, 9-13 RFID, 15/16 range, 17 buzzer, 18 ring).
- `nix develop`, `pio run`, and `wokwi-cli lint` all pass as-is; `wokwi-install` had to be run once to populate `.wokwi/bin/wokwi-cli.real` (not yet present in this environment). `src/config.h` holds the spec's constants verbatim, no logic yet.
- Next: T01 (peripheral bring-up + card UIDs) — restore the full `diagram.json` peripherals (RFID/HC-SR04/OLED/ring/buzzer) removed here for the minimal T00 lint target, and read card UIDs via serial to fill `SEED_CARDS`.
- T01 (2026-11-27): `diagram.json` now wires MFRC522/SSD1306/NeoPixel ring/buzzer (no LiDAR/HC-SR04 yet). `Feedback` (feedback.h/cpp) gives non-blocking `ringFill`/`ringProgress`/`buzzerTone` (via core `tone()`, which runs on its own FreeRTOS task) /`oledShow`; `NfcReader` (nfc_reader.h/cpp) does a 1 s same-UID debounce and prints `[NFC] uid=<HEX> result=raw`. `main.cpp` is throwaway: cycles ring/OLED/buzzer every 2 s and polls the reader.
- All 6 Wokwi preset cards' UIDs are in the Seed card UIDs table (read by the user in the VS Code simulator, in order blue/green/yellow/red/tag/fob); `SEED_CARDS` in `config.h` holds blue→Alice, red→Bob.
- Next: T02 (LiDAR chip + UART driver) — build the custom `chip-tf-luna-sim` chip; `diagram.json` still needs the LiDAR UART wiring (GPIO 6/7) and the HC-SR04 fallback is still absent if T02 wants it for comparison.
- T02 (2026-11-28): `chips/tf-luna-sim.chip.{c,json}` emits a 9-byte TF-Luna frame every 10 ms with live `distance`/`strength`/`noise`/`fault` sliders; `wokwi.toml` registers it and `diagram.json` wires `lidar1` TX→GPIO 6, RX→GPIO 7. `LidarUart` (lidar_uart.h/cpp) implements `RangeSensor`: resync on `0x59 0x59`, checksum drop (`badFrames()`), `valid=false` when strength 0, `sensorOk()=false` + one-shot `takeFaultEvent()` after 500 ms of silence. `Hcsr04` (hcsr04.h/cpp) is the same interface behind `-DRANGE_SENSOR_HCSR04` (not in the diagram, pins 15/16, blocking `pulseIn`).
- To know: `pio run` and `wokwi-cli lint` pass and the chip compiles (`wokwi-cli chip compile chips/tf-luna-sim.chip.c -o chips/tf-luna-sim.chip.wasm`; it drops a gitignored `chips/wokwi-api.h` next to it — that header is the authoritative API reference). The scenario could NOT be executed (see Blockers: free plan has no CI token), so the serial assertions in `test/scenarios/lidar.test.yaml` are unverified; `main.cpp` is still throwaway and prints `[RANGE] cm=.. strength=.. valid=..` at 2 Hz plus `[SENSOR] ok=false reason=sensor_fault` once per fault (that `[SENSOR]` line is new, spec 16 does not define one).
- Next: T03 (state machine + host tests) — it needs a `native` env in `platformio.ini` (there is none yet) and consumes `RangeSample`/`sensorOk()` from `range_sensor.h`.
