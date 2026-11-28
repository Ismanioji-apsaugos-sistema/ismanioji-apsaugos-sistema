# Fix prompt — T06 (Web API, auth and SSE)

You are fixing review findings on task **T06** in a fresh session. You did not write this code and
you have not seen the review. Everything you need is below; do not re-derive it.

## Context you need

- Project: NFC security system, ESP32-S3, Wokwi simulation. Project rules: `CLAUDE.md`.
- Task file: `docs/tasks/T06.md`. Authoritative specs for this fix:
  `docs/spec/07-web-api.md` (endpoints, auth, error shape) and `docs/spec/16-serial.md`
  (serial line formats — tests depend on these exactly). Read only those two.
- The code under review is `src/web_api.{h,cpp}` (new in T06) and the T06 additions to
  `src/main.cpp`. Read `src/web_api.cpp` in full once (506 lines) before editing; it is the centre
  of every finding.
- Library is `esp32async/ESPAsyncWebServer@^3.12.1` in `.pio/libdeps/esp32-s3/ESPAsyncWebServer/`.
  Grep it for a signature if you need one; do not fetch its README or any URL.

## Files you may edit — nothing else

```
src/web_api.h
src/web_api.cpp
src/main.cpp
docs/api-smoke.md
docs/manual-tests/T06-web-api.md
PROGRESS.md
```

**Do not change anything outside these files.** In particular do not touch `src/config.h`,
`src/state_machine.{h,cpp}`, `src/card_store.*`, `src/event_log.*`, `platformio.ini` or any test
file. If a fix seems to need one of them, stop and record it in `PROGRESS.md` under Blockers
instead.

## Findings to fix

### 1 (major) — `GET /api/log` can exhaust the heap

`src/web_api.cpp:312-337`. The route is unauthenticated and accepts `limit` up to `MAX_LOG` (500).
`log_->tail(limit, before)` returns a `std::vector<String>` of up to 500 lines (~56 KB), the
response body is then grown with `body +=` (Arduino `String` reallocates about every 16 bytes) to
~43 KB, and `req->send(200, type, body)` copies it a third time. Peak transient heap ~150-190 KB
alongside WiFi and AsyncTCP buffers.

Fix: clamp the request to 100 entries — replace
`if (limit == 0 || limit > MAX_LOG) limit = 50;` with `if (limit == 0 || limit > 100) limit = 50;`.
Keep `total` coming from `log_->count()` so clients can still page with `before`.

**Acceptance check:** `GET /api/log?limit=500` returns at most 100 entries and a `total` equal to
the real log count. Add the `limit=500` curl to `docs/api-smoke.md` with a comment that it clamps.

### 2 (major) — the 1 KB body limit is not the limit, and two error paths break the spec shape

`src/web_api.cpp:310`, `:400`, `:505` all call `.setMaxContentLength(2048)` while
`checkBodySize(req, 1024)` (`:168`) rejects over 1024. So a 1.5 KB body is fully buffered in heap
before being refused; a body over 2 KB gets `request->send(413)` straight from the library
(`AsyncJson.cpp:154`), bare text, no JSON; and because
`AsyncCallbackJsonWebHandler::canHandle` (`AsyncJson.cpp:126-141`) returns false unless
`Content-Type: application/json`, a form-encoded body falls through to the library's plain-text
404. `docs/tasks/T06.md` step 5 says "Request size limit 1 KB for JSON bodies; reject others with
400", and spec 07 says errors are *always* `{"error":"<code>","message":"<text>"}`.

Fix: change all three `.setMaxContentLength(2048)` to `.setMaxContentLength(1024)`; keep
`checkBodySize` as-is. In `setupRoutes()` register
`server_.onNotFound([this](AsyncWebServerRequest* req) { sendError(req, 404, "not_found", "no such route"); });`

**Acceptance check:** every HTTP error response from the device is valid JSON with `error` and
`message` keys. `curl -i -X POST .../api/login -d 'pin=1234'` (no JSON content type) returns 404
with that JSON body, not plain text.

### 3 (major) — `portMAX_DELAY` on `io_mutex_` blocks the AsyncTCP task and `loop()`

`io_mutex_` is taken with `portMAX_DELAY` in `src/web_api.cpp:124`, `:321`, `:344`, `:357`, `:416`.
Under that lock, work can take tens to hundreds of milliseconds: `CardStore::save()` rewrites two
whole files on every add/remove, and `EventLog`'s trim rewrites up to 400 lines. Route handlers run
on AsyncTCP's task, which must never block. Symmetrically `src/main.cpp:436` (`web_api.tick()` →
`buildStatusJson()`) takes the same mutex from `loop()` once per second only to read
`cards_->list().size()`, so a handler's flash write freezes the state machine, siren and OLED.

Fix, two parts:

a. In every route handler, replace the blocking take with a bounded one and fail loudly:
```cpp
if (xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50)) != pdTRUE) {
    sendError(req, 503, "busy", "storage busy");
    return;
}
```
(`logAndPush` has no `req`; there just skip the append and still call `notifyLog` — or keep
`portMAX_DELAY` only in `logAndPush` if that reads cleaner, and say which you chose in PROGRESS.)

b. Remove the `tick()`-path take entirely: add `uint16_t cards = 0;` to `struct WebStatus`
(`src/web_api.h:38-45`), set it in `src/main.cpp`'s per-tick snapshot block (around `:388-395`)
from `cards.list().size()` inside the `IoLock` scope `loop()` already uses, and make
`buildStatusJson()` read `s.cards` instead of calling `cards_->list()`.

**Acceptance check:** `grep -n portMAX_DELAY src/web_api.cpp` shows no hit inside a route handler
registered in `setupRoutes()`, and `buildStatusJson()` no longer mentions `cards_`.

### 4 (major) — learn-mode label is unvalidated

`src/web_api.cpp:388-392` only rejects an empty `label`. Any other bytes are stored by
`CardStore::add()` and echoed by `GET /api/cards`. `jsonEscape` (`:17`) escapes `"` and `\` and
drops `\n`/`\r`, but passes every other control byte through, which is invalid inside a JSON string.
The same bytes also reach the OLED via `feedback.cardAccepted(ev.now_ms, g_learn_label)`
(`src/main.cpp:235`), and T07's HTML page will render the label.

Fix: in the learn handler, after the empty check, require 1-15 bytes where every byte satisfies
`c >= 0x20 && c <= 0x7E` and is none of `<`, `>`, `&`, `"`. Otherwise
`sendError(req, 400, "bad_request", "label must be 1-15 printable chars");` and return.

**Acceptance check:** `-d '{"label":"<script>x</script>"}'` returns 400 and adds no card;
`-d '{"label":"Guest"}'` still works. Add the rejected case to `docs/api-smoke.md`.

### 5 (major) — a card scanned in learn mode prints no `[NFC]` line

`src/main.cpp:225-238`. The learn branch of `handleCardEvent()` returns before the
`[NFC] uid=%s result=...` line that the known (`:259`) and unknown (`:268`) branches both print.
`docs/spec/16-serial.md` requires every NFC read to be echoed so `wait-serial` can assert on it,
and T08's learn scenario has nothing to wait for.

Fix: inside the learn branch, before `logAndPush`, add
`Serial.printf("[NFC] uid=%s result=%s\n", ev.uid_hex, ok ? "ok" : "denied");`
Do not invent a new `result=` value — spec 16's grammar is `ok|denied`.

**Acceptance check:** the line matches `docs/spec/16-serial.md`'s `[NFC] uid=... result=ok|denied`
form exactly. Add a row for it to `docs/manual-tests/T06-web-api.md`'s table (expected serial line
+ what it proves).

### 6 (major) — `millis()` wraparound drops the PIN lockout and expires fresh tokens

Absolute deadline comparisons: `src/web_api.cpp:279` (`now < lockout_until_ms_`), `:163`
(`now < t.expires_ms`), and `src/main.cpp:375` (`ev.now_ms >= g_learn_until_ms`). At the ~49.7-day
`millis()` wrap, `lockout_until_ms_` wraps to a small value, the comparison is instantly false and
the 30 s lockout stops applying — unlimited PIN guessing. The token check fails the same way in
reverse (fresh tokens read as expired), and learn mode latches on. `tick()` at `:83` already uses
the correct wrap-safe form.

Fix: compare signed differences.
- `:279` → `if ((int32_t)(now - lockout_until_ms_) < 0) { ...423... }`
- `:163` → token valid when `(int32_t)(now - t.expires_ms) < 0`
- `src/main.cpp:375` → `if (g_learn_active && (int32_t)(ev.now_ms - g_learn_until_ms) >= 0) g_learn_active = false;`

**Acceptance check:** no remaining `<`/`>=` comparison of a `millis()` value against a stored
absolute deadline in either file; `grep -n "int32_t)(now" src/web_api.cpp` shows both sites.
Behaviour must be unchanged at boot (`lockout_until_ms_ == 0` must not mean "locked out"): verify
that `(int32_t)(now - 0) < 0` is false for a normal `now`.

### 7 (major) — the 5×-wrong-PIN smoke command cannot pass as written

`docs/api-smoke.md:24-27`. The loop posts `-d '{"pin":"0000"}'` with no
`-H 'Content-Type: application/json'`, so curl sends form encoding, the JSON handler declines it
and all five requests 404. This is the command behind the task's own "wrong PIN x5 gives 423"
acceptance item and step 7 of `docs/manual-tests/T06-web-api.md`, so the manual test would record a
FAIL (or a false PASS) against lockout code that actually works.

Fix: add `-H 'Content-Type: application/json'` to the loop body. Keep the file at or under 30 lines
(the task caps it; it is 28 now) — fold the `echo` onto the curl line if you need the room.

**Acceptance check:** every `POST` curl in `docs/api-smoke.md` that sends `-d` also sends
`-H 'Content-Type: application/json'`. Verify with
`grep -c "Content-Type: application/json" docs/api-smoke.md` against the number of `-d` uses, and
re-check `wc -l docs/api-smoke.md` ≤ 30.

### 8 (major, do NOT fix in code) — `/api/config` validates values that nothing applies

`src/web_api.h:76-82` and `src/web_api.cpp:443-501` validate and round-trip `exit_delay_s`,
`entry_delay_s`, `trip_min_cm`, `trip_pct` and `trip_samples` into a RAM-only struct no one reads.
Arming still uses the `config.h` macros, and `src/main.cpp:381-387` computes `remaining_ms` from
`EXIT_DELAY_S`/`ENTRY_DELAY_S` directly. A client that sets `exit_delay_s=60` gets a 200, sees 60
on the next `GET`, and still gets 20 s.

The real fix needs `src/config.h` and `src/state_machine.cpp`, which you may not edit. So:

Fix: in `PROGRESS.md` under Blockers, update the existing T06 config entry so it **names the task
that owns the work** (T09 "Hardening + README" is the natural home) and states the intended design
in one sentence: the `config.h` delay/trip macros become runtime globals `StateMachine` reads, and
`WebApi::Config` writes them under a mutex. Also add one line to
`docs/manual-tests/T06-web-api.md`'s config row noting the values are accepted but not yet applied,
so whoever runs it does not file it as a bug.

**Acceptance check:** the Blockers entry names a task id, and the manual-test config row says the
values are display-only for now.

### Cheap minors — fix these too

9. `src/web_api.cpp:256`, `:271`, `:397`: `xQueueSend(cmd_queue_, &cmd, 0)`'s return is discarded,
   so a full 8-deep queue silently drops an ARM while the client sees 200. Wrap all three:
   `if (xQueueSend(cmd_queue_, &cmd, 0) != pdTRUE) { sendError(req, 503, "busy", "command queue full"); return; }`
   **Check:** no bare `xQueueSend` remains in `src/web_api.cpp`.
10. `src/web_api.cpp:417`: `DELETE /api/cards/{uid}` answers `200 {"cards":n}` for a UID that was
    never stored (`cards_->remove()`'s false return only gates the log entry). After releasing the
    mutex, add `if (!ok) { sendError(req, 404, "not_found", "no such card"); return; }`.
    **Check:** deleting an unknown UID returns 404; deleting a seeded one still returns
    `{"cards":n}` with `n` decremented.
11. `src/web_api.cpp:498`: `setPin(new_pin)` leaves all four `tokens_` valid for their full 5-minute
    TTL, so a session minted with the leaked PIN survives the PIN change. After `setPin`, add
    `memset(tokens_, 0, sizeof(tokens_)); next_token_slot_ = 0;`.
    **Check:** after `POST /api/config` with a `new_pin`, the token used to make that very request
    returns 401 on the next protected route. Note this in the manual-test doc so it is not read as
    a regression.
12. `src/web_api.cpp:501-502`: `config_ = next;` and `logAndPush("config_changed", "web", "")` run
    unconditionally, so `POST /api/config` with `{}` burns a flash log entry; repeated calls evict
    real history 100 entries at a time. Track a `bool changed = false;` set in each of the six field
    blocks and only assign and log when it is true (return the current config either way).
    **Check:** `POST /api/config -d '{}'` returns 200 with the current config and emits no
    `[LOG] ... type=config_changed` line.
13. `src/web_api.cpp:163`: the bearer token is compared with `tok.equals()` (byte-wise, early exit)
    while the PIN hash correctly uses `constantTimeEqual` at `:239`. Use the helper that is already
    in the file: after a `tok.length() == 32` check, compare with
    `constantTimeEqual((const uint8_t*)tok.c_str(), (const uint8_t*)t.value, 32)`. Combine this with
    finding 6's expiry change in the same line.
    **Check:** a valid token still authenticates; a token differing only in its last character is
    rejected.

Skipped on purpose — do not change: arm/disarm/learn returning the pre-command status snapshot
(inherent to the queue design, documented), the 47-byte `detail` truncation in the SSE `log` event
(latent only), and the missing null checks on `xSemaphoreCreateMutex`/`xQueueCreate` in `begin()`.

## Commands to run

```sh
pio run 2>&1 | tail -40
pio test -e native 2>&1 | tail -40        # must stay 39/39
wokwi-cli lint                            # expect the 2 pre-existing infos, nothing new
```

`pio run` must pass. Do **not** try to run the headless simulator
(`wokwi-cli . --scenario ...`) — this project is on the free Wokwi plan and it always returns
`API Error: Unauthorized`. Anything that needs a running sim stays `unverified` in
`docs/manual-tests/T06-web-api.md`; keep that file's `Status: unverified` line and its
one-action-per-row table format (template: `docs/manual-tests/T02-lidar.md`).

If build output is long or a step fails, use the `log-reader` subagent rather than pasting it.

## When you are done

1. Update `PROGRESS.md`: set the T06 row's status to `fixed` with the new commit hash, set the
   T06 row in the Review log table's "Fix status" column to `fixed (N of 15) — see docs/reviews/T06-review.md`,
   and add a short Decisions line for any finding you handled differently than suggested above
   (say which, and why).
2. One commit, message exactly: `T06-fix: <summary>` (one line, e.g.
   `T06-fix: log limit cap, 1 KB body limit, bounded io_mutex, label validation, millis wrap`).
3. Then `git tag T06-fixed`. Never `git push`. Never commit `.pio/`, `.wokwi/` or `*.wasm`.
4. Final answer: 5 lines max — which findings are fixed, which are not, and what is next.
