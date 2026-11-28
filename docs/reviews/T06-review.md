# T06 review — Web API, auth and SSE (full)

Reviewed: 2026-11-28 · Commits: `dd10563`, `4819d41` · Diff: `scripts/task-diff.sh T06`
Spec read: `docs/spec/07-web-api.md`, `08-event-log.md`, `13-layout.md`, `15-config.md`, `16-serial.md`
Library claims verified first-hand in `.pio/libdeps/esp32-s3/ESPAsyncWebServer/src/` (pinned 3.12.x).

## Verdict: PASS-WITH-FIXES

0 blocker / 8 major / 7 minor. Nothing is architecturally wrong — the queue + cached-snapshot
split respects spec 13, auth is built correctly, and the PIN really never reaches serial. The
majors are an unauthenticated heap-exhaustion path, a body-limit/error-shape mismatch with the
task's own step 5, two blocking-lock hazards, an unvalidated label, a missing spec-16 serial
line, a `millis()` wrap that drops the PIN lockout, and the smoke command for the task's key
security check being unrunnable as written.

## Findings

| # | severity | file:line | problem | why it matters | suggested fix |
|---|---|---|---|---|---|
| 1 | major | `src/web_api.cpp:312` | `GET /api/log` is unauthenticated and accepts `limit` up to `MAX_LOG` (500); the body is built three times over in RAM — `tail()` returns a `std::vector<String>` of up to 500 lines (~56 KB), then `body +=` grows an Arduino `String` to ~43 KB reallocating on nearly every append (ESP32 `String` rounds capacity to 16 bytes), then `req->send(200, type, body)` copies it again into the response. | `curl 'http://host/api/log?limit=500'` from an unauthenticated client peaks at ~150-190 KB of transient heap on a device that also hosts WiFi + AsyncTCP buffers. Repeat it and the allocation fails inside `String::changeBuffer` or `AsyncBasicResponse` → dropped response or abort. A remote reset of an alarm panel is a security bug, not just a leak. | Cap the request: `if (limit == 0 \|\| limit > 100) limit = 50;`. Better, emit the array through `req->beginChunkedResponse` / `AsyncResponseStream` so the body is never fully resident. `total` still comes from `log_->count()`. |
| 2 | major | `src/web_api.cpp:310` (also `:400`, `:505`, `:168`) | Task step 5 is "request size limit 1 KB for JSON bodies; reject others with 400". Actual behaviour: `.setMaxContentLength(2048)` buffers up to 2 KB into `request->_tempObject` *before* `checkBodySize(req, 1024)` can reject it; bodies over 2 KB get `request->send(413)` from the library (`AsyncJson.cpp:154`), not 400; and `AsyncCallbackJsonWebHandler::canHandle` (`AsyncJson.cpp:126-141`) returns false unless `Content-Type: application/json`, so any other body type falls through to the library's bare-text 404 with no handler registered. | Three separate deviations: the 1 KB limit isn't the limit (2 KB is), and 413/404 plain-text responses break spec 07's "Errors: always `{"error":"<code>","message":"<text>"}`", which T07's page and T08's pytest will parse. | `.setMaxContentLength(1024)` on all three JSON handlers (then `checkBodySize` is belt-and-braces, keep it); add `server_.onNotFound([this](auto* r){ sendError(r, 404, "not_found", "no such route"); })` in `setupRoutes()` so every error carries the spec shape. |
| 3 | major | `src/web_api.cpp:124` (also `:321`, `:344`, `:357`, `:416`) and `src/main.cpp:436` | `io_mutex_` is always taken with `portMAX_DELAY`, from *both* sides. Under the lock a handler can run `CardStore::save()` (full rewrite of two files, 256×8 + 256×16 bytes — see `card_store.h:17-24`) or `EventLog`'s 400-line trim rewrite. Meanwhile `loop()` → `web_api.tick()` → `buildStatusJson()` takes the same mutex every second just to read `cards_->list().size()`. | Two symmetric stalls: (a) an AsyncTCP route handler blocks indefinitely on LittleFS work done by `loop()` (e.g. `!floodlog`'s 600 appends), and ESPAsyncWebServer handlers must never block — the TCP task backs up and clients time out; (b) `loop()` blocks on a handler's flash rewrite, so `StateMachine::handle()`, `Feedback::apply()` and therefore the siren and OLED freeze for the duration. | In handlers use `xSemaphoreTake(io_mutex_, pdMS_TO_TICKS(50))` and `sendError(req, 503, "busy", "storage busy")` on timeout. Remove the `tick()`-path take entirely by carrying the card count in `WebStatus` (add `uint16_t cards;`), written by `loop()` which already holds the lock for its own calls — both `src/web_api.h` and `src/main.cpp` are in `touches:`. |
| 4 | major | `src/web_api.cpp:388` | `POST /api/cards/learn` accepts any non-empty `label`: only emptiness is checked, then it is `strncpy`'d into `WebCommand`, stored by `CardStore::add()`, and echoed by `GET /api/cards`. `jsonEscape` (`:17`) handles `"`/`\` and drops `\n`/`\r` but passes every other C0 control byte (`\t`, `\x01`…) through verbatim, which is invalid inside a JSON string per RFC 8259. | A label of `a<img src=x onerror=alert(1)>` is stored and later rendered by T07's page (`<script>` is the vector this review's scope flags as XSS, and the label is where it enters); a label containing `\t` makes `GET /api/cards` fail strict parsers including `json.loads` in T08's pytest. The same bytes also reach the OLED via `feedback.cardAccepted(ev.now_ms, g_learn_label)` (`src/main.cpp:235`). | Validate in the handler before queueing: require 1-15 bytes, each `>= 0x20 && <= 0x7E` and not one of `<`, `>`, `&`, `"`; otherwise `sendError(req, 400, "bad_request", "label must be 1-15 printable chars")`. |
| 5 | major | `src/main.cpp:225-238` | The learn-mode branch of `handleCardEvent()` returns before the `[NFC] uid=%s result=...` line that both other branches print (`:259`, `:268`). A card scanned while learn mode is active produces an `[LOG] ... type=card_added` line but no `[NFC]` line. | Spec 16's opening sentence is "Every state change, NFC read and log entry is echoed on `Serial` … so `wait-serial` can assert on it", and CLAUDE.md makes spec-16 lines non-negotiable because tests depend on them. T08's learn-mode scenario has nothing to wait on, and `docs/manual-tests/T06-web-api.md`'s learn row can't be verified from serial. | Print `Serial.printf("[NFC] uid=%s result=%s\n", ev.uid_hex, ok ? "ok" : "denied")` in the learn branch (the spec's grammar is `ok\|denied`; a full table is unnecessary), before the `logAndPush`. |
| 6 | major | `src/web_api.cpp:279` (also `:163`, `src/main.cpp:375`) | Deadlines are compared as absolute values against `millis()`: `now < lockout_until_ms_`, `now < t.expires_ms`, `ev.now_ms >= g_learn_until_ms`. When `millis()` is within the deadline interval of the 2^32 ms (~49.7 day) wrap, `lockout_until_ms_` wraps to a small number and `now < lockout_until_ms_` is immediately false. | The 30 s PIN lockout silently stops applying — unlimited PIN guessing in that window — and symmetrically a freshly issued token reads as already expired (401 on every protected route) while learn mode latches on. `tick()` at `:83` already uses the correct wrap-safe form, so the codebase disagrees with itself. | Compare signed differences: `if ((int32_t)(now - lockout_until_ms_) < 0)` for the lockout, `(int32_t)(now - t.expires_ms) < 0` for token validity, `(int32_t)(ev.now_ms - g_learn_until_ms) >= 0` for learn expiry. |
| 7 | major | `docs/api-smoke.md:24-27` | The 5×-wrong-PIN loop — the command behind the task's own "wrong PIN x5 gives 423" acceptance item and `docs/manual-tests/T06-web-api.md` step 7 — posts `-d '{"pin":"0000"}'` with no `-H 'Content-Type: application/json'`. curl then sends `application/x-www-form-urlencoded`, `canHandle` rejects it (`AsyncJson.cpp:138`) and the request 404s. Every other login/config/learn command in the file does pass the header. | The documented check returns five 404s, never a 401 or the 423 the doc says to expect, and `pin_fail`/`pin_lockout` are never logged. Whoever runs the manual test will record a FAIL against working lockout code — or, worse, a PASS by pattern-matching the non-200s. | Add `-H 'Content-Type: application/json'` to the loop body. Keep it under the 30-line cap (currently 28 lines) by folding the `echo` onto the curl line. |
| 8 | major | `src/web_api.h:76-82`, `src/web_api.cpp:443-501` | `GET/POST /api/config` validates and round-trips `exit_delay_s`/`entry_delay_s`/`trip_min_cm`/`trip_pct`/`trip_samples` into a RAM-only struct that nothing reads. Arming and tripping still use the `config.h` macros, and `src/main.cpp:381-387` computes `remaining_ms` from `EXIT_DELAY_S`/`ENTRY_DELAY_S` directly. | Spec 07 presents the config endpoint as authoritative, so a client that sets `exit_delay_s=60` gets a 200, sees 60 on the next `GET`, and still gets a 20 s exit delay. A settings pane in T07 will be a convincing lie. Correctly out of T06's `touches:` (`config.h`/`state_machine.cpp` aren't listed) and noted in PROGRESS Blockers — but that note names no owning task, so it can silently never happen. | Do not fix inside T06. Make the Blockers entry name the task that owns it (T09 "Hardening" is the natural home) and state the design: `config.h` macros become runtime globals `StateMachine` reads, `WebApi::Config` writes them under `status_mutex_`. |
| 9 | minor | `src/web_api.cpp:256` (also `:271`, `:397`) | `xQueueSend(cmd_queue_, &cmd, 0)` return value is discarded. `cmd_queue_` is 8 deep; if `loop()` is stalled (see #3) the send fails and the command vanishes. | The client gets `200` plus a status body and believes the system armed. For an alarm panel a silently lost ARM is the worst available failure mode. | `if (xQueueSend(cmd_queue_, &cmd, 0) != pdTRUE) { sendError(req, 503, "busy", "command queue full"); return; }` on all three routes. |
| 10 | minor | `src/web_api.cpp:257` (also `:272`, `:398`) | Arm/disarm/learn answer with `sendStatus(req)`, i.e. the *pre-command* cached snapshot (the command is still queued, and the cache only refreshes on the next 50 ms tick). `POST /api/arm` therefore returns `"state":"disarmed"`, and `POST /api/cards/learn` returns `"learn_mode":false`. | Spec 07 says these "return status", which a caller will reasonably read as the resulting status; a single-shot curl or T08 assertion on the response body will fail even though the firmware is correct. | Cheapest honest fix: document it in the route comment and in `docs/manual-tests/T06-web-api.md` ("state updates on the next `/api/status` or SSE `status` push"). Alternatively return the optimistic next state (`exit_delay` / `disarmed` / `learn_mode:true`). |
| 11 | minor | `src/web_api.cpp:417` | `DELETE /api/cards/{uid}` ignores `cards_->remove()`'s false return and answers `200 {"cards":n}` for a UID that was never stored; `ok` is used only to decide whether to log. | A client can't tell a deletion from a no-op, and the T08 negative case ("delete an unknown card") has no distinguishable response to assert on. | `if (!ok) { sendError(req, 404, "not_found", "no such card"); return; }` after releasing the mutex. |
| 12 | minor | `src/web_api.cpp:498` and `:501-502` | (a) `setPin(new_pin)` leaves all four `tokens_` valid, so a token minted with the old PIN still works for its full 5-minute TTL. (b) `config_ = next; logAndPush("config_changed", "web", "")` run unconditionally, so `POST /api/config` with `{}` writes a flash log entry for a no-op. | (a) Changing the PIN is the action a user takes when they believe it leaked; it should end existing sessions. (b) A client polling `POST /api/config` can fill the 500-entry ring with empty `config_changed` entries, evicting real history 100 at a time. | After `setPin`, `memset(tokens_, 0, sizeof(tokens_)); next_token_slot_ = 0;`. Track a `changed` bool across the five field blocks + `new_pin` and only assign/log when it is true. |
| 13 | minor | `src/web_api.cpp:163` | `tok.equals(t.value)` is a byte-wise early-exit compare. The task required constant-time compare for the PIN hash (correctly done at `:239` via `constantTimeEqual`) but the bearer token is compared variably. | A 128-bit random token over LAN is not realistically brute-forced by timing, so this is low risk — but `constantTimeEqual` is already in the file, which makes the inconsistency free to remove. | `if (t.value[0] && (int32_t)(now - t.expires_ms) < 0 && tok.length() == 32 && constantTimeEqual((const uint8_t*)tok.c_str(), (const uint8_t*)t.value, 32)) return true;` |
| 14 | minor | `src/web_api.cpp:90` | The SSE `log` event escapes `detail` into `char esc[48]`, truncating at 47 bytes, while `EventLog::append` writes the untruncated detail to `/log.jsonl`. | The same `seq` can carry different `detail` over SSE than over `GET /api/log`, so a T07 page that merges the live stream with a fetched page shows two versions of one entry. Today's details (UIDs, `baseline=200`) are short, so this is latent. | Size `esc` to the detail limit `event_log.cpp` uses (and bump `buf[160]` to match, re-checking the `snprintf` worst case: ~60 literal + 20 digits + type + source + detail). |
| 15 | minor | `src/web_api.cpp:59-60` | `status_mutex_ = xSemaphoreCreateMutex()` and `cmd_queue_ = xQueueCreate(...)` are used without checking for `nullptr`, and `setupRoutes()`/`server_.begin()` run regardless. `nextCommand` guards `cmd_queue_`, but `cachedState()`/`buildStatusJson()`/`setStatus()` pass a possibly-null handle to `xSemaphoreTake`. | Allocation at boot with WiFi just up is not guaranteed; the failure mode is a null-handle `assert` inside FreeRTOS on the first HTTP request rather than a degraded server. | `if (status_mutex_ == nullptr \|\| cmd_queue_ == nullptr) { Serial.println("[BOOT] web_api alloc failed"); return; }` before `setupRoutes()`. |

## What was checked and found fine

- **Spec 07 endpoint table, row by row**: every path, method and auth class matches, including the
  deliberate "no token" on `/`, `/api/status`, `/events`, `/api/arm`, `/api/login`, `/api/log`
  (spec's `[default]`: status and log readable without auth) and token on the other six.
- **JSON shapes**: `/api/status` has all nine keys in the spec's order with the right types;
  `/api/login` returns `{"token":"<32 hex>","expires_s":300}` (16 random bytes → 32 hex, `TOKEN_TTL_S`);
  `/api/log` is `{"entries":[...],"total":n}` and is genuinely newest-first (the reverse loop at
  `:329` over `tail()`'s oldest-first output); `/api/log/clear` → `{"total":0}`;
  `/api/cards` → `{"cards":[{"uid","label"}]}`; `DELETE` → `{"cards":n}`; `sendConfig` omits
  `new_pin`, so spec 07's "write-only" holds. Error bodies are always `{"error","message"}`
  with 400/401/409/423 used as the spec assigns them (404/413 gaps are finding #2).
- **SSE `log` payload is byte-identical in shape to `EventLog`'s own JSONL line** —
  `{"seq","t","type","source","detail"}`, compared against `src/event_log.cpp:41`. Spec 08's field
  list and `source` vocabulary (`card`/`web`/`sensor`/`system`) are respected; web-originated
  entries use `"web"`.
- **PIN handling**: `grep -n "Serial\." src/web_api.cpp` returns nothing at all, so no PIN, hash,
  salt or token can reach serial from this module; `pin_fail`/`pin_lockout` are logged with an
  empty `detail`; the `pin` parameter reaches only `strlen`, `memcpy` and `mbedtls_sha256`.
  Salt is 16 fresh `esp_fill_random` bytes per write, hash is SHA-256 over `salt‖pin`, stored in
  NVS under `alarm/pin_salt`+`pin_hash`, seeded from `PIN_DEFAULT` only when absent, and compared
  with `constantTimeEqual` over all 32 bytes. `new_pin` is validated as 4-8 ASCII digits.
- **Lockout semantics**: 5th failure sets `lockout_until_ms_`, resets `pin_fails_`, logs
  `pin_lockout` and answers 423 (earlier failures 401) — matches spec 07 and the task's wording.
  Lockout is re-checked before the PIN is even read. (Wrap behaviour is finding #6.)
- **Token store**: 4 slots, round-robin `next_token_slot_` evicts in insertion order
  ("oldest evicted"), TTL from `TOKEN_TTL_S`, values never logged, `X-Token` lookup rejects empty
  and expired slots.
- **`X-Token` actually arrives**: ESPAsyncWebServer 3.x stores every request header
  unconditionally (`WebRequest.cpp:708`), so no `collectHeaders()` call is needed — this was worth
  confirming because it silently breaks all six protected routes on older forks.
- **SSE client cap and thread safety**: `authorizeConnect` returning `events_.count() < 4` admits
  at most 4 concurrent clients (the connecting client is not yet in `_clients`). `AsyncEventSource`
  guards both its message queue and its client list internally (`_lockmq`, `_client_queue_lock`,
  `AsyncEventSource.h:139/247`), so calling `send()`/`count()` from `loop()` while AsyncTCP mutates
  the list is safe, and disconnected clients are reaped by the library — no leak. Keep-alive is
  effectively the unconditional 1 Hz `status` push (the library sends only `retry:` on connect,
  no periodic ping), and that push is paced with wrap-safe unsigned subtraction at `:83` and
  skipped entirely when `count() == 0`.
- **Spec 13 separation**: `web_api.cpp` never calls `StateMachine::handle()` or any hardware.
  Commands cross task boundaries via `cmd_queue_`, drained only by `loop()`, which stays the single
  caller of the state machine; status crosses via `status_mutex_`. `Effect::StartLearn` is honoured
  in `loop()` only after the state machine actually emits it, so a learn request outside DISARMED
  cannot latch learn mode. No `delay()` anywhere in the module, and the 409 pre-checks resolve
  T03-fix's deferred finding 6 as PROGRESS claims.
- **Fixed-buffer arithmetic**: worst-case `snprintf` lengths for `buildStatusJson` (~186 of 256),
  `sendConfig` (~115 of 160), `sendError` (~40 + two literals of 192) and `notifyLog` (~143 of 160)
  all fit; `jsonEscape`'s two guards (`di + 2 < dst_len`, `di + 3 >= dst_len`) keep the terminator
  in bounds for both the escaped and unescaped paths; `writePinLocked`/`checkPin` clamp `pin_len`
  to 8 before `memcpy` into `buf[24]`; `newToken`'s `snprintf(hex + i*2, 3, ...)` fills 32 chars
  plus NUL into `hex[33]`.
- **`AsyncURIMatcher::prefix` is real** in the pinned library (`ESPAsyncWebServer.h:1099`), and the
  `HTTP_DELETE`-only prefix route cannot shadow `POST /api/cards/learn` (different method, and the
  learn handler is registered first anyway). Empty and non-hex UIDs are rejected with 400 by
  `parseHexUid` before anything is removed.
- **Injection**: the `/` placeholder is a constant string with no interpolation (no XSS). The only
  attacker-influenced value that reaches `EventLog` from this module is the DELETE route's
  `uid_hex`, and it has already passed `parseHexUid` (hex only, even length ≤ 14) — no log
  injection. `sendError` messages are all compile-time constants. (Labels are finding #4.)
- **Config validation ranges**: exit 5-120 s and entry 1-60 s per the task; `trip_min_cm` 1-500,
  `trip_pct` 1-100, `trip_samples` 1-20 are the agent's judgement, documented as such in PROGRESS
  Decisions, and all five reject non-numeric JSON via the `| -1` default. Defaults come from
  `config.h`, matching spec 15's numbers exactly (`EXIT_DELAY_S=20`, `ENTRY_DELAY_S=5`,
  `TRIP_MIN_CM=20`, `TRIP_PCT=15`, `TRIP_SAMPLES=3`, `LEARN_MODE_S=15`, `MAX_LOG=500`,
  `PIN_MAX_FAILS=5`, `PIN_LOCKOUT_S=30`, `TOKEN_TTL_S=300`).
- **Boot path**: `WiFi.begin(WIFI_SSID, "", WIFI_CHANNEL)` uses spec 15's `Wokwi-GUEST` / channel 6;
  `[BOOT] alarm v0.1 ip=%s` matches spec 16 character for character; `io_mutex` is created before
  any `CardStore`/`EventLog` call; the server starts before the sensing task, and an HTTP request
  arriving in that window sees a valid default snapshot rather than garbage.
- **`io_mutex` coverage in `main.cpp`**: every pre-existing `cards.*`/`event_log.*` call site was
  wrapped (`:141`, `:229`, `:244`, `:283`, `:293`, `:309`, `:316`, `:322`), and every one releases
  the lock before `notifyLog`/`Serial.printf` — no lock held across an SSE send, no nested takes,
  so no deadlock. (The blocking duration is finding #3.)
- **Tests**: no host unit tests are possible for this module (it needs the Arduino/AsyncTCP stack),
  and REST tests are explicitly T08's scope, so their absence is not a finding. `pio run` and
  `pio test -e native` (39/39, `state_machine.*` untouched) are recorded as passing in PROGRESS.
  Sim-dependent items are handled per CLAUDE.md: `docs/api-smoke.md` (28 lines, under the task's
  30-line cap) covers all thirteen endpoints plus SSE, `docs/manual-tests/T06-web-api.md` carries
  `Status: unverified` with a per-row expected serial line, and PROGRESS Blockers says so plainly
  rather than claiming a pass. Commit `T06: web api` and tag `T06-done` both exist.
- Negative cases the smoke/manual docs do **not** yet cover, for T08 rather than a fix here:
  missing/garbage `X-Token` on each protected route, `POST /api/arm` while already armed (409),
  `POST /api/disarm` while disarmed (409), out-of-range config values (400), a 5th SSE client
  (rejected), and an over-size body.
