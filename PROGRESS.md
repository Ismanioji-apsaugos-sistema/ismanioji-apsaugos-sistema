# Progress tracker

Update after every task or review. Keep entries short. Status: `todo` | `doing` | `built` (awaiting review) | `reviewed` | `fixing` | `done` | `blocked`.

| ID | Task | Model / effort | Review | Status | Commit | Date |
|---|---|---|---|---|---|---|
| T00 | Env + base project + web smoke test | sonnet / medium | none | done | d360253 | 2026-11-27 |
| T01 | Peripheral bring-up + card UIDs | sonnet / medium | none | todo | | |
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

## Decisions (append only, newest last)
- 2026-11-27: Only ONE custom chip (`tf-luna-sim`). NFC (MFRC522), OLED, NeoPixel ring and buzzer are native Wokwi parts. Do not write PN532 or other custom chips unless a native part proves insufficient. Revisit after T02: if the chip workflow was smooth, a second chip is cheap.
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
