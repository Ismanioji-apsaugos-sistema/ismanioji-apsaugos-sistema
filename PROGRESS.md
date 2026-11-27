# Progress tracker

Update after every task or review. Keep entries short. Status: `todo` | `doing` | `built` (awaiting review) | `reviewed` | `fixing` | `done` | `blocked`.

| ID | Task | Model / effort | Review | Status | Commit | Date |
|---|---|---|---|---|---|---|
| T00 | Env + base project + web smoke test | sonnet / medium | none | todo | | |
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
`PENDING`. Set to `PASS` (ESP32 serves HTTP at localhost:8180 on our license) or `FAIL` (use fallback, see docs/PROMPTS.md P8).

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
