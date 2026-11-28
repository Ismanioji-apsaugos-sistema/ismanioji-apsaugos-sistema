You are fixing review findings for task **T05** (card store + event log) in this project. You have not seen the review conversation — everything you need is below. Read `docs/reviews/T05-review.md` for full context/reasoning if anything here is unclear, but the findings are restated below so you don't strictly need it.

**Files you may change:** `src/event_log.cpp`, `src/event_log.h`, `src/main.cpp`, `platformio.ini`, `docs/manual-tests/T05-persist.md`, `PROGRESS.md`. Do not change anything outside this list (in particular, do not touch `src/card_store.*`, `src/state_machine.*`, or `test/scenarios/persist.test.yaml`).

Fix findings 1-3 (blocker/major). Findings 4-7 are minor — fix only if cheap; otherwise leave them as open items in `PROGRESS.md`'s Blockers/Decisions section with a one-line note referencing this review, do not silently drop them.

## Finding 1 (major) — unescaped JSON in EventLog::append
`src/event_log.cpp`, the `snprintf` that builds the JSONL line in `EventLog::append()` (look for the line containing `"\"seq\":%u,\"t\":%u,\"type\":\"%s\"..."`). It interpolates `type`/`src`/`detail` into a JSON string with no escaping. A `"`, `\`, or `\n` in `detail` produces invalid JSON or — for `\n` specifically — injects a forged extra line into `/log.jsonl`.

**Fix:** before formatting, escape `"` → `\"`, `\` → `\\`, and strip/replace any `\n`/`\r` in `type`/`src`/`detail` (a small helper that copies char-by-char into a local buffer, dropping/escaping as needed, is enough — no need to pull in `ArduinoJson` for three short strings unless you prefer it). Apply it to all three fields since any of them could carry caller-supplied text in the future, not just `detail`.

**Acceptance check:** add a case to whatever test harness exists for this (if none, a quick manual check is enough): call `append("test", "system", "a\"b\nc")` and confirm the resulting line in `/log.jsonl` (or what's echoed on `[LOG]`) is a single valid JSON-parseable line with no embedded raw newline. `pio run` must still pass.

## Finding 2 (major) — wrong expected count in the manual test
`docs/manual-tests/T05-persist.md`, steps 8-10 assert `count=500` after flooding 600 entries, starting from whatever count accumulated in steps 1-7 (currently 9, not a multiple of 100). The actual trim rule (drop 100 whenever `count_ > 500`) only ever lands on exactly 500 when the pre-flood count is a multiple of 100 — with `C=9` the real result is `401 + ((9+600-501) mod 100) = 409`, not 500.

**Fix (pick one):**
- (a) Insert a `!clearlog` step immediately before the `!floodlog` step (step 8), so the log starts empty (`C=0`) before flooding — then `401 + ((0+600-501) mod 100) = 500` and the existing assertions (`count=500`) become correct. Update the step numbering/table and the "what it proves" column to mention the log was cleared first.
- (b) If you'd rather not change the step sequence, change the assertions in steps 8-10 to describe the actual relationship instead of a hard-coded number: e.g. "count <= 500, and `!logstat` immediately before vs. after `!reboot` (step 10) reports the same number" — the persistence proof doesn't need the number to be exactly 500, just stable across reboot.

Either way, re-derive the exact expected number (or the generic rule) and make sure the table's "Expect on serial" column is something a tester can actually verify as PASS, not something that will read as a false FAIL on correct code.

**Acceptance check:** re-read the full step sequence from a cold log and confirm your own arithmetic matches what you wrote in the doc. No code changes needed for this finding — it's a doc-only fix. Status stays `unverified` (nobody has run it yet) unless you're the one pasting real serial output, which you're not expected to do here.

## Finding 3 (major) — DEBUG_CMDS unconditionally in the default/only env
`platformio.ini` currently has:
```
[env:esp32-s3]
...
build_flags =
    -DARDUINO_USB_CDC_ON_BOOT=0
    -DDEBUG_CMDS
```
This is the project's only hardware env, so every build ships the PIN-free `!addcard`/`!removecard`/`!clearlog` serial commands — a bypass of spec 06's "card enrol/remove needs PIN" rule via serial access.

**Fix:** split into two envs — keep `env:esp32-s3` as the "release" env without `-DDEBUG_CMDS`, and add a new `env:esp32-s3-debug` that extends it (`extends = env:esp32-s3`) and adds `-DDEBUG_CMDS` to its own `build_flags`. Update `docs/manual-tests/T05-persist.md`'s Setup section to say `pio run -e esp32-s3-debug` (and build/upload accordingly) instead of the bare `pio run`. Do not change `[env:native]`.

**Acceptance check:** `pio run -e esp32-s3` succeeds and does **not** define `DEBUG_CMDS` (the `#ifdef DEBUG_CMDS` block in `main.cpp` should compile out — you can sanity-check by grepping the build log for the flag, or trust the `platformio.ini` change). `pio run -e esp32-s3-debug` succeeds and does define it. If `[platformio]`'s `default_envs` currently points at `esp32-s3`, leave it there (release should be the default) unless that breaks something else you observe — if so, note why in `PROGRESS.md` instead of silently picking a different default.

## Commands to run
- `pio run 2>&1 | tail -40` (both envs, see above)
- `pio test -e native 2>&1 | tail -40` (should stay 39/39 — this diff shouldn't touch `state_machine.*` at all)

## Wrap-up
Update `PROGRESS.md`: the T05 row's Review column/fix status, and a short Decisions/Blockers note for any of findings 4-7 you deferred (reference "T05 review finding N").

Commit with message starting `T05-fix: <summary>` (one commit). Do not tag `T05-fix-done` or anything — that's the caller's call, not yours, unless you're also told to re-review.
