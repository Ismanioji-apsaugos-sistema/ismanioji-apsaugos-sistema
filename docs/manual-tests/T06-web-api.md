# Manual test: T06 — web API, auth and SSE

No `.test.yaml` here: everything below is `curl` against the sim's forwarded
port, which has no confirmed `wokwi-cli` scenario step (same reason T05's
serial-input steps are manual-only). Commands are in `docs/api-smoke.md`.

Status: **unverified** · Firmware: release build (`pio run`, env `esp32-s3`) —
no `-DDEBUG_CMDS` needed, this test drives the device over HTTP only ·
Last updated 2026-11-28

## Setup

1. `pio run`.
2. Open the folder in VS Code → Command Palette → **Wokwi: Start Simulator**.
3. In a separate terminal, run the `curl` commands from `docs/api-smoke.md`
   in order against `http://localhost:8180`. Keep the serial monitor open
   too — `[STATE]`/`[LOG]` lines are the authoritative proof a web request
   actually reached the state machine, since the HTTP response for
   `/api/arm`/`/api/disarm`/`/api/cards/learn` can race loop()'s own queue
   drain and show the pre-transition state.

## Steps

| # | Action | Expect | What it proves |
|---|---|---|---|
| 1 | `GET /api/status` | 200, `{"state":"disarmed",...,"cards":2,...}` | status works unauthenticated, seed cards loaded |
| 2 | `POST /api/arm` | 200 status JSON; serial shows `[STATE] DISARMED->EXIT_DELAY src=web` then (after `EXIT_DELAY_S`) `->ARMED` | arm is accepted from DISARMED, no token needed |
| 3 | `POST /api/arm` again (still armed/exit-delay) | `409 {"error":"bad_state",...}` | re-arm is refused outside DISARMED |
| 4 | `POST /api/login` with `{"pin":"1234"}` | 200 `{"token":"<32 hex>","expires_s":300}` | default PIN accepted, token issued |
| 5 | `POST /api/disarm` with `X-Token` from step 4 | 200 status; serial shows `[STATE] ...->DISARMED src=web` | token-gated disarm works |
| 6 | `POST /api/disarm` without `X-Token` | `401 {"error":"unauthorized",...}` | missing token rejected |
| 7 | 5x `POST /api/login` with `{"pin":"0000"}` | first 4: `401 bad_pin`; 5th: `423 locked_out`; serial shows one `[LOG] ... type=pin_fail` per attempt then `type=pin_lockout` — **no `0000`/`1234` ever appears on serial** | lockout triggers at 5 fails, PIN never logged |
| 8 | `GET /api/log?limit=5` | 200 `{"entries":[...],"total":N}`, newest first | log read works, matches serial seq order reversed |
| 9 | `POST /api/cards/learn` (token, disarmed, `{"label":"Guest"}`), then tap an unlisted card | 200 status; serial shows `[NFC] uid=<uid> result=ok` then `[LOG] ... type=card_added src=web detail=<uid>` | learn mode enrolls the next scanned card, and the scan is echoed on serial like every other NFC read |
| 10 | `GET /api/cards` (token) | 200 `{"cards":[...,{"uid":"<uid>","label":"Guest"}]}` | new card appears in the list |
| 11 | `DELETE /api/cards/<uid>` (token, the one just added) | 200 `{"cards":2}` | delete works, count drops back to the seed cards |
| 12 | `DELETE /api/cards/<uid>` again (same uid, already gone) | `404 {"error":"not_found",...}` | deleting an unknown card is distinguishable from a real delete |
| 13 | `GET /events` (SSE, `curl -N`), then trigger any state change in another terminal | an `event: status` block appears within ~1s, and an `event: log` block appears right after the triggering action | SSE status/log both work |
| 14 | Open 5 concurrent `curl -N /events` connections | the 5th gets rejected (connection closes without an SSE stream) | the 4-client cap is enforced |
| 15 | `POST /api/config` (token) with `{"exit_delay_s":8}`, then `GET /api/config`, then `POST /api/arm` and time the countdown | 200 echoes `"exit_delay_s":8` on both; the following arm leaves `exit_delay` after ~8 s, not the compiled 20 s | config changes round-trip **and** take effect: T09 wired them through `WebApi::takeTuning()` → `StateMachine::setTuning()`. The values are RAM-only, so a restart returns to 20 s |
| 16 | `POST /api/config` (token from step 4) with `{"new_pin":"4321"}`, then reuse that same token on `GET /api/cards` | config POST returns 200; the reused token now gets `401 {"error":"unauthorized",...}` | changing the PIN invalidates all existing sessions, including the one that made the change |

## Result

Paste the serial output / curl responses under a dated heading and set
Status above to `PASS`/`FAIL`. Record the outcome in `PROGRESS.md` too.

<!-- 2026-11-__: PASS/FAIL
```
<output>
```
-->
