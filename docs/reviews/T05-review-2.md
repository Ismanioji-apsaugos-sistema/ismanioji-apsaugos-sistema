# T05 re-review — card store + event log (fix pass)

Re-review of `docs/reviews/T05-review.md`'s findings against fix commit **`27fbd7e`**
("T05-fix: escape JSONL log fields, split DEBUG_CMDS into its own env, fix flood-count oracle").
Files the fix touched: `src/event_log.cpp`, `platformio.ini`, `docs/manual-tests/T05-persist.md`,
`PROGRESS.md`. Per the re-review mandate I checked only (a) whether each original finding is fixed
correctly and (b) whether the fix introduced a new defect in the same files — plus the two
knock-on surfaces the fixer's own note called out (shared logging behaviour, every build config).

Verified first-hand rather than taken from `PROGRESS.md`:
`pio run -e esp32-s3` **SUCCESS** (RAM 16.4%, flash 30.7%), `pio run -e esp32-s3-debug`
**SUCCESS** (flash 30.8%), `pio test -e native` **39/39 passed**. The fixer's build claims hold.

## Verdict: FAIL

1 blocker / 2 major / 5 minor.

All three original blocker/major findings are substantively fixed in the source, and finding 2's
arithmetic is now provably right. The FAIL is for one consequence nobody traced: the env split
(finding 3) moved the firmware to a build directory `wokwi.toml` does not point at, so the manual
test that is the *only* executable proof of this task's "600 appended events leave exactly 500"
Done-when item can no longer be run at all — and it fails silently, by booting the stale release
binary. The remedy is two lines of doc/config plus a Blockers entry.

## Status of the original findings

| orig # | severity | status |
|---|---|---|
| 1 | major | **partially fixed** — `/log.jsonl` is protected; the `[LOG]` serial line still emits raw fields (R1), and two gaps remain in the new helper (R2, R3) |
| 2 | major | **fixed, verified** — arithmetic re-derived against `trimIfNeeded()`; residual fragility only (R4) |
| 3 | major | **fixed in `platformio.ini`, but it broke the verification path** (R5, R6, R7) |
| 4-7 | minor | **deferred as agreed**, each with a reason recorded in `PROGRESS.md` Blockers. Checked and accepted: #4's reason (fixing it needs a new `[NFC] result=` value, and spec 16 is exact-match) is sound, #5/#7 were explicitly optional in the original review, #6 waits on NTP. No action. |

## Findings

| # | severity | file:line | problem | why it matters | suggested fix |
|---|---|---|---|---|---|
| R5 | blocker | `wokwi.toml:3-4` vs `docs/manual-tests/T05-persist.md:16` | `wokwi.toml` hardcodes `firmware = '.pio/build/esp32-s3/firmware.bin'` and `elf = '.pio/build/esp32-s3/firmware.elf'`. After the env split the doc's Setup says `pio run -e esp32-s3-debug`, whose artifacts land in `.pio/build/esp32-s3-debug/`. The VS Code Wokwi extension reads `wokwi.toml`, so it boots `.pio/build/esp32-s3/firmware.bin` — the **release** binary, which no longer defines `DEBUG_CMDS`. I confirmed both paths exist after building both envs, so there is no "firmware not found" error to warn the tester. | Steps 4-11 of `T05-persist.md` are every `!addcard`/`!removecard`/`!clearlog`/`!floodlog`/`!logstat`/`!reboot` action — i.e. the whole 600-event trim proof (this task's first Done-when item) and the whole reboot-persistence proof. Run as written, the tester types `!floodlog` into firmware that has no `handleDebugLine()` at all, sees nothing, and records a FAIL against correct code. That is exactly the false-negative class original finding 2 existed to remove, reintroduced by the fix for finding 3. `wokwi.toml` is outside T05's `touches:`, so the fixer was right not to edit it — but CLAUDE.md then requires logging it under Blockers, and it was not logged. | Doc-only, inside the manual-test file: add a Setup step 2, "edit `wokwi.toml`'s `firmware`/`elf` to `.pio/build/esp32-s3-debug/firmware.{bin,elf}` before starting the simulator, and revert it afterwards", and say in the same breath why (`wokwi.toml` has one hardcoded env). Then add a `PROGRESS.md` Blockers entry naming the task that owns a permanent answer (T09 "Hardening + README" is the natural home: either per-env `wokwi.toml` support or a documented copy step). |
| R1 | major | `src/event_log.cpp:72` | The fix escapes `type`/`src`/`detail` into `esc_*` for the JSONL line (`:55-63`) but `Serial.printf("[LOG] ... detail=%s\n", ..., type, src, detail)` still prints the **raw** pointers. A `detail` containing `\n` therefore still splits into two serial lines and can forge a line that looks like a second `[LOG]` — or like a `[STATE]`/`[NFC]`/`[DEBUG]` line. `PROGRESS.md`'s T05-fix Decisions entry records this as deliberate ("plain text, not JSON, no spec-16 format change"). | The reasoning is half right — spec 16's `[LOG]` line is plain text, so no format change is owed — but it misses that serial is the *assertion surface*. `wait-serial` in every `test/scenarios/*.test.yaml`, every `docs/manual-tests/*` row, and `docs/manual-tests/T06-web-api.md:14-16` ("`[STATE]`/`[LOG]` lines are the authoritative proof a web request actually reached the state machine") all trust it. Original finding 1 was filed because `EventLog` is the shared API later tasks feed web-supplied strings into; the fix closed the file half of that vector and left the half the tests read. | Print the escaped copies: `Serial.printf("[LOG] seq=%u t=%u type=%s src=%s detail=%s\n", (unsigned)seq, (unsigned)t, esc_type, esc_src, esc_detail);`. No current caller contains `"`, `\`, `\n` or `\r`, so every serial line in every scenario and manual-test doc is byte-identical — only pathological input differs. Correct the Decisions entry to match. |
| R6 | major | `docs/manual-tests/T06-web-api.md:7` | Still reads: Firmware: default build (`-DDEBUG_CMDS` on, from `platformio.ini`)`. False since `27fbd7e` — the default/release env no longer defines it. `T05-persist.md` was updated; this sibling doc was not, and neither was `PROGRESS.md`'s Blockers list. | The user is being asked to run this doc next (it is `unverified` and queued in T06's handoff note). A stale claim about which firmware is under test is how a tester mis-attributes a result; here it is harmless only by luck — I checked, and T06's manual test uses no `!` command, so `pio run` at `:12` is genuinely the right build. | One-line correction: Firmware: release build (`pio run`, env `esp32-s3`) — no `-DDEBUG_CMDS` needed; this test drives the device over HTTP only`. The file is outside T05's `touches:`, so if the fixer will not edit it, log it in `PROGRESS.md` Blockers against T06 instead — but do not leave it stating the opposite of the truth. |
| R3 | minor | `src/event_log.cpp:55` and `:60` | The new escape buffers are `esc_type[48]`, `esc_src[16]`, `esc_detail[96]` — 160 bytes of content — but they are formatted into `char line[160]`, of which only 92 bytes are available (47 bytes of literal template + up to 10 digits of `seq` + 10 of `t` = 67). `snprintf` then truncates mid-string, writing a line with no closing `"` or `}`. `escapeJson` itself is bounds-safe (both guards checked: `w + 1 < out_size` for the plain path, `w + 2 >= out_size` break for the two-byte escape, terminator always in range). | Not raised to major because it is pre-existing (the raw `detail` truncated identically before the fix) and no current caller comes close — the longest details in the tree are `exit_delay_refused` (18) and an IP (15). But the fix chose buffer sizes that now *endorse* a 95-char detail, and the consequence is worse than truncation: `EventLog::tail()` returns raw lines and T06's `GET /api/log` splices them straight into `{"entries":[...]}`, so one truncated line makes the whole API response invalid JSON. `parseSeq` still recovers `seq`, so `count_`/`next_seq_` survive a reboot. | Either size the output buffer to fit (`char line[256]`), or clamp the inputs to what fits (`esc_detail[64]`, `esc_type[24]`) so truncation is a documented field limit rather than a malformed line. State the chosen limit in the `EventLog::append` comment in `src/event_log.h`. |
| R2 | minor | `src/event_log.cpp:21` | `escapeJson` drops `\n`/`\r` and escapes `"`/`\`, but passes every other C0 control byte through verbatim (`\t`, `\b`, `\f`, `0x01`-`0x1F`, `0x7F`). RFC 8259 requires `U+0000`-`U+001F` to be escaped inside a JSON string. | The original review's suggested fix said "at minimum strip/replace `\n`/`\r`", so this meets the letter of the request and the record-injection vector (the dangerous part) is closed. Residual: a `\t` in a `detail` still yields a line that strict parsers reject — including `json.loads` in T08's planned pytest and anything T07's page does with `/api/log`. | In the existing `if`, drop or replace any `c < 0x20 || c == 0x7F` instead of just `\n`/`\r`: `if ((unsigned char)c < 0x20 || (unsigned char)c == 0x7F) continue;` — one changed condition, same helper. |
| R4 | minor | `docs/manual-tests/T05-persist.md:32-33` | The oracle is fixed and now provably correct — I re-derived it against `trimIfNeeded()` (`src/event_log.cpp:78-101`: trims only when `count_ > MAX_LOG`, drops exactly 100) and simulated the sequence: appends 1-500 leave count 1-500, append 501 trims 501→401, appends 502-600 climb 402→500. `!clearlog` first makes the pre-flood count 0, so `count=500` is exact. It is still an **exact-equality** oracle, though: any unrelated `[LOG]` entry landing between step 8 and step 9 shifts the result to 401-499. That is more likely than it was when the original review was written, because T06 has since added `main.cpp` logging for every state transition and every web request. | A stray sensor fault or card tap during the few seconds between the two typed commands reproduces the original false-FAIL, just with a different number. | Add one sentence to step 9: "if any `[LOG]` line other than the flood's own appears between steps 8 and 9, repeat step 8 before continuing — the expected 500 assumes the log was empty at the start of the flood." |
| R7 | minor | `platformio.ini:32-36` | `default_envs = esp32-s3` (`:12`) is unchanged, so bare `pio run` — the command in `CLAUDE.md:43`, in every task's Done-when, and in `docs/spec/17-acceptance.md`'s A13 — no longer compiles the `DEBUG_CMDS` branch at all. About 60 lines of `handleDebugLine()` in `src/main.cpp` are now outside the project's standard build. | Both envs do build today (I verified). But nothing in the normal workflow will notice when they stop: a later task editing `CardStore`/`EventLog` APIs can break the debug commands and still see a green `pio run`, and the breakage would only surface when a user runs a manual test. The `extends` form is correct PlatformIO, so this is purely about which env gets built. | Cheapest: set `default_envs = esp32-s3, esp32-s3-debug` so `pio run` builds both (adds ~17 s; it does mean a second `.pio/libdeps/esp32-s3-debug/` tree, which already exists). Otherwise add `pio run -e esp32-s3-debug` to `CLAUDE.md`'s Commands list — but that file is outside `touches:`, so the `default_envs` route is the one a fixer can actually take. |
| R8 | minor | `PROGRESS.md:12` and the Review log row for T05 | Fix bookkeeping is incomplete against CLAUDE.md's "Definition of finished": the T05 row reads `done` with commit **`20b141c`** (the pre-fix commit) rather than `27fbd7e`; the Review log's Fix status cell says `fixed (3 of 3), commit (T05-fix below)` — a placeholder that never received the hash; no `T05-fix` handoff note was added; and there is no `T05-fixed` tag, although `T03-fixed` and `T04-fixed` both exist. | The commit column is what a later session (or the FINAL review) uses to find what was actually shipped; pointing it at the pre-fix commit hides the escaping and env changes entirely. Marking the row `done` while the manual test is unrunnable (R5) also overstates the state. | Set the commit cell to `27fbd7e`, replace the placeholder with the same hash, add the three-line T05-fix handoff note, `git tag T05-fixed`, and leave the status at `fixing` until R5 is resolved. |

## What was checked and found fine

- **Finding 2 is genuinely fixed, not just plausibly fixed.** Re-derived the trim rule from source
  (`count_ > MAX_LOG` → drop exactly 100, `MAX_LOG=500` from `src/config.h:12`) and walked all 600
  appends; the doc's inline formula `401 + ((0+600-501) mod 100) = 500` is correct, and `!clearlog`
  is what makes the `0` true. `EventLog::clear()` removes the file and zeroes `count_` but
  deliberately leaves `next_seq_` alone, so `seq` stays monotonic across the clear — which is what
  step 11's post-reboot `begin()` re-count relies on.
- **Step renumbering is internally consistent**: old 8-10 became 9-11, and step 11's back-reference
  ("same number as step 10") follows the new numbering. Step 7's "skip to step 8" still lands
  somewhere sensible. Only the Setup preamble at `:18` is stale ("steps 5-9 require typing" — it is
  now steps 4-11); fold that into the R4 edit.
- **`escapeJson` is memory-safe.** Both bounds guards hold for the one-byte and two-byte paths, the
  NUL is always written in range, and the empty-string case (`escapeJson("")`, which T06 passes for
  `pin_fail`/`config_changed`) yields `out[0] = '\0'` rather than reading past the end. It is a
  file-local helper in an anonymous namespace, so it adds no new public surface.
- **No spec-16 regression.** `[LOG] seq=%u t=%u type=%s src=%s detail=%s` is unchanged, and because
  no current caller passes a character the escaper would alter, every asserted serial line in
  `test/scenarios/persist.test.yaml`, `lidar.test.yaml` and all four manual-test docs is still
  byte-identical. (That the serial line prints the *raw* fields is R1 — a residual hole, not a
  format change.)
- **`test/scenarios/persist.test.yaml` is unaffected by the env split.** Read it in full: it uses
  only `set-control` on `rfid1` and `wait-serial` on `[BOOT]`/`[NFC]`/`[STATE]`/`[LOG]` lines, none
  of which come from a `DEBUG_CMDS` path, so the release env is the right build for it. (It remains
  unrunnable here for the pre-existing free-plan reason, correctly recorded in Blockers.)
- **The `platformio.ini` split is syntactically and semantically correct**: `extends = env:esp32-s3`
  plus `build_flags = ${env:esp32-s3.build_flags}` re-expands the parent's flags rather than
  shadowing them, so `-DARDUINO_USB_CDC_ON_BOOT=0` survives into the debug env; `lib_deps`,
  `board_build.filesystem = littlefs` and `lib_ignore` are inherited; `env:native`
  (`build_src_filter = -<*> +<state_machine.cpp>`) is untouched, which is why the 39 host tests are
  unaffected. Flash delta between the envs is 1,316 bytes — consistent with `handleDebugLine()`
  being the only difference.
- **The security objection behind finding 3 is actually resolved**: a release `pio run` binary
  contains no `!addcard`/`!removecard`/`!clearlog`, so the PIN-free serial path to the allow-list
  and the audit log is gone from shipped builds, which is what spec 06's PIN requirement needed.
- **Builds and tests re-run here, not taken on trust**: `pio run -e esp32-s3` SUCCESS,
  `pio run -e esp32-s3-debug` SUCCESS, `pio test -e native` 39/39. The debug build emits
  ArduinoJson 7 `containsKey()` deprecation warnings — they come from T06's `src/web_api.cpp`, not
  from anything this fix touched, and they are warnings, so A13 ("no warnings treated as errors")
  still holds. Out of scope here; worth a line in T06's fix pass.
- **Minor findings 4-7 were deferred with reasons, not silently dropped**, each as its own
  `PROGRESS.md` Blockers bullet, and the deferral matches what the original review asked for (#5 and
  #7 were marked optional there; #6 waits on NTP; #4's reason — that it needs a new `[NFC] result=`
  value and spec 16 is exact-match — is a legitimate reason to want a dedicated task).
- **No new race, blocking call or heap growth**: the fix adds 160 bytes of stack to
  `EventLog::append` and three bounded loops; it introduces no allocation, no `delay()`, no new
  caller, and no change to who touches `EventLog` (still `loop()` only in T05 terms — T06's
  `io_mutex` handles the task it later added).
- **Tests for the new behaviour**: none exist and none are practical — `event_log.cpp` is excluded
  from the `native` env's `build_src_filter`, and `escapeJson` is file-local, so the escaping rule
  is covered by neither a host test nor any manual-test row (no debug command can put a `"` into a
  `detail`: `!floodlog` writes `flood=%d` and `!addcard` logs the UID hex, not the label). Not filed
  as a finding because closing it needs either a new debug hook or T08's REST tests driving a card
  label through `POST /api/cards/learn`; flagging it here so T08 picks it up.
