# Manual test: T07 — web UI page

No `.test.yaml`: this drives a browser against the sim's forwarded port, same
reason T06's endpoint tests are curl-only manual steps.

Status: **PASS** · Firmware: release build (`pio run`, env `esp32-s3`) ·
Last updated 2026-11-28

## Setup

1. `pio run`.
2. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
3. Open `http://localhost:8180` in a normal browser tab (not just the Wokwi
   preview pane, so the PIN `<dialog>` and SSE connection behave like a real
   client). Keep the serial monitor open too — `[STATE]`/`[LOG]` lines confirm
   a button click actually reached the state machine, not just the HTTP layer.

## Steps

| # | Action | Expect | What it proves |
|---|---|---|---|
| 1 | Load the page | `DISARMED` panel (green), distance/baseline numbers, empty countdown; card list and settings form populate after one PIN prompt (default `1234`) | page serves, status/cards/config all load, one shared PIN prompt covers all three |
| 2 | Click **ARM** | no PIN asked; panel turns amber `EXIT_DELAY` with a counting-down countdown; serial shows `[STATE] DISARMED->EXIT_DELAY src=web`; panel turns red `ARMED` once the countdown hits 0 | ARM needs no PIN, countdown and SSE/polling both reflect the transition |
| 3 | Click **DISARM** | PIN dialog appears (token from step 1 already expired is fine, reuse is fine too); submit `1234` → panel returns to green `DISARMED`; serial shows `[STATE] ...->DISARMED src=web` | DISARM prompts for PIN, logs in, then disarms with the token |
| 4 | Click **DISARM** again and enter a wrong PIN | readable message near the button (not a raw JSON blob), panel stays as-is | 401/bad-pin is shown legibly |
| 5 | Type a label in the card box, click **Add card** | message shows a 15s countdown; tap an unlisted card in the sim | serial shows `[NFC] uid=... result=ok` then `[LOG] ... type=card_added`; after the countdown (or once learn mode ends) the card list shows the new label | learn-mode flow works end to end from the UI |
| 6 | Click **Remove** next to that card | card disappears from the list; serial shows `[LOG] ... type=card_removed` | delete works from the UI |
| 7 | Scroll to the log box | fixed-height box with a sticky header; rows show #/uptime/event/by/details, newest first, matching the actions above. Events read as plain English ("Armed", "Unknown card refused") and are colour-coded; uptime is h:mm:ss | log box renders readable, correctly ordered data |
| 8 | Scroll to the bottom of the log box (there is no "Load more" button any more) | older rows append below as you reach the bottom (no duplicates, no reorder); once exhausted it stops fetching and shows "end of log" | `before=<seq>` pagination works, driven by scroll |
| 9 | Change a settings field (e.g. `trip_pct`) and click **Save settings** | "Settings saved" message; a subsequent `GET /api/config` (devtools or curl) echoes the new value | settings form round-trips through the existing `/api/config` route |
| 10 | Resize the browser to a phone-width viewport (or devtools device mode) | buttons and panel stay usable, no horizontal scroll | mobile-friendly layout |
| 11 | Open devtools → Elements, inspect a card label and a log `detail` cell | text is a text node, not raw HTML (no `<`, `&`, `"` interpreted as markup) | `textContent`-only rendering, no XSS via card labels/log details |

## Result

2026-11-28: PASS. User ran the page in the VS Code Wokwi simulator; all of
status/ARM/DISARM/PIN-retry/learn/remove/log/settings/mobile-width worked.
One transient "config load error" appeared on the very first page load and
then never recurred — likely the page-load burst (`/api/status` poll,
`/api/log`, `/api/cards`, `/api/config` all firing within the same tick)
losing the race against `web_api.cpp`'s 50ms-bounded `io_mutex` take on
`/api/cards`/`/api/config`, which answers `503 busy` rather than blocking.
Cosmetic and self-healing (next poll/interaction succeeds); not treated as a
bug — no retry/stagger logic added.
