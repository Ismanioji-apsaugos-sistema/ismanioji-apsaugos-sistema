# Progress tracker

Update after every task or review. Keep entries short. Status: `todo` | `doing` | `built` (awaiting review) | `reviewed` | `fixing` | `done` | `blocked`.

| ID | Task | Model / effort | Review | Status | Commit | Date |
|---|---|---|---|---|---|---|
| T00 | Env + base project + web smoke test | sonnet / medium | none | done | d360253 | 2026-11-27 |
| T01 | Peripheral bring-up + card UIDs | sonnet / medium | none | done | PLACEHOLDER_COMMIT | 2026-11-27 |
| T02 | LiDAR chip + UART driver | opus / high | full | todo | | |
| T03 | State machine + host tests | sonnet / high | full | todo | | |
| T04 | Feedback + hardware integration (no web) | sonnet / medium | lite | todo | | |
| T05 | Card store + event log | sonnet / medium | lite | todo | | |
| T06 | Web API, auth, SSE | sonnet / high | full | todo | | |
| T07 | Web UI page | sonnet / medium | none | todo | | |
| T08 | Scenarios + REST tests | sonnet / medium | lite | todo | | |
| T09 | Hardening + README | sonnet / low | none | todo | | |
| FINAL | Whole-project acceptance review | opus / high | n/a | todo | | |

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
- 2026-11-27: `wokwi-cli` headless sim needs a separate CI token (`wok_...` from wokwi.com/dashboard/ci), distinct from the VS Code extension's free simulator license — the first token the user supplied was the VS Code license string and got `API Error: Unauthorized`. Added `.envrc`/`.envrc.local` (direnv) so `WOKWI_CLI_TOKEN` loads automatically; `.envrc.local` is gitignored, never committed. Outside `touches:` for T01 but done at explicit user request. UIDs for this task were read by the user directly in the VS Code Wokwi simulator instead of via `wokwi-cli`.
- 

## Blockers / open questions
- 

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
