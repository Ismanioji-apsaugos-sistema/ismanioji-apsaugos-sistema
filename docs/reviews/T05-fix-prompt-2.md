# Fix prompt — T05, second fix pass

You are fixing re-review findings on task **T05** in a fresh session. You did not write this code
and you have not seen the re-review. Everything you need is below.

Background in one paragraph: T05 added `CardStore` and `EventLog`. A first review
(`docs/reviews/T05-review.md`) raised 3 major findings; a fix commit `27fbd7e` addressed all three,
and a re-review (`docs/reviews/T05-review-2.md`) confirmed the source fixes are correct but found
that one of them — moving `-DDEBUG_CMDS` out of the default PlatformIO env — silently broke the
only executable verification path for this task. That is what you are fixing, plus four small
residuals in the same files.

## Context you need

- Project rules: `CLAUDE.md`. Status tracker: `PROGRESS.md`. Task file: `docs/tasks/T05.md`.
- Specs to read, and only these: `docs/spec/08-event-log.md` (log format and the 500-entry rule)
  and `docs/spec/16-serial.md` (serial line formats — these must match exactly; tests assert on
  them).
- Files to open first: `src/event_log.cpp` (123 lines, read it all), `platformio.ini`,
  `wokwi.toml`, `docs/manual-tests/T05-persist.md`.
- Do **not** run the simulator. This project is on the free Wokwi plan and
  `wokwi-cli . --scenario ...` always returns `API Error: Unauthorized`. Anything needing a running
  sim stays `unverified` in the manual-test doc.

## Files you may edit — nothing else

```
src/event_log.cpp
src/event_log.h
platformio.ini
docs/manual-tests/T05-persist.md
docs/manual-tests/T06-web-api.md
PROGRESS.md
```

**Do not change anything outside these files.** In particular do not edit `wokwi.toml` (finding 1
is deliberately a doc fix — see below), `src/main.cpp`, `src/card_store.*`, `src/state_machine.*`,
`CLAUDE.md`, any `docs/spec/*` file, or any file under `test/`. If a fix seems to need one of them,
stop and record it in `PROGRESS.md` under Blockers instead.

## Findings to fix

### 1 (blocker) — the manual test boots the wrong firmware, silently

`wokwi.toml:3-4` hardcodes:

```toml
firmware = '.pio/build/esp32-s3/firmware.bin'
elf = '.pio/build/esp32-s3/firmware.elf'
```

Commit `27fbd7e` moved `-DDEBUG_CMDS` into a new `env:esp32-s3-debug`, and
`docs/manual-tests/T05-persist.md:16` now says `pio run -e esp32-s3-debug`. Those artifacts land in
`.pio/build/esp32-s3-debug/`, which `wokwi.toml` does not reference, so the VS Code Wokwi extension
boots the **release** binary — which contains no `handleDebugLine()` at all. Both paths exist on
disk after a normal build, so there is no error message: steps 4-11 of the manual test (every
`!addcard`/`!removecard`/`!clearlog`/`!floodlog`/`!logstat`/`!reboot` action, i.e. the entire
600-event trim proof and the entire reboot-persistence proof, which together are this task's first
two Done-when items) just do nothing, and the tester records a FAIL against correct code.

Fix, doc-only — `wokwi.toml` is outside T05's `touches:`, so do not edit it:

a. In `docs/manual-tests/T05-persist.md`'s `## Setup`, insert a step between the current 1 and 2:
   point `wokwi.toml`'s `firmware` and `elf` at `.pio/build/esp32-s3-debug/firmware.bin` /
   `firmware.elf` before starting the simulator, and revert both lines afterwards. Say why in the
   same step (`wokwi.toml` names exactly one build directory, and `-DDEBUG_CMDS` now lives in a
   second env), so nobody "cleans up" the instruction later.
b. Add a `PROGRESS.md` Blockers entry naming the task that owns a permanent answer — **T09
   (Hardening + README)** — stating the choice it has to make: either a documented per-env
   `wokwi.toml` switch or folding the debug commands behind a runtime flag so one binary serves
   both.

**Acceptance check:** reading `docs/manual-tests/T05-persist.md` top to bottom and following it
literally results in the simulator running a binary that contains `handleDebugLine()`. The Blockers
entry names T09 explicitly.

### 2 (major) — the `[LOG]` serial line still prints unescaped fields

`src/event_log.cpp:72`:

```cpp
Serial.printf("[LOG] seq=%u t=%u type=%s src=%s detail=%s\n", (unsigned)seq, (unsigned)t, type, src, detail);
```

`27fbd7e` escapes `type`/`src`/`detail` into `esc_type`/`esc_src`/`esc_detail` at `:55-58` for the
JSONL line, but this `printf` still uses the raw pointers. A `detail` containing `\n` therefore
still splits into two serial lines and can forge something that looks like a second `[LOG]`, or
like a `[STATE]`/`[NFC]`/`[DEBUG]` line. Serial is the assertion surface for every
`test/scenarios/*.test.yaml` `wait-serial` step and every manual-test row, so this is the half of
the original log-injection finding that the tests actually read.

Fix: pass the escaped copies instead —

```cpp
Serial.printf("[LOG] seq=%u t=%u type=%s src=%s detail=%s\n", (unsigned)seq, (unsigned)t, esc_type, esc_src, esc_detail);
```

Then correct the `PROGRESS.md` Decisions entry from `27fbd7e` that claims "The `[LOG]` Serial line
is unaffected"; it should now say the serial line prints the escaped copies and that this is not a
spec-16 format change.

**Acceptance check:** `docs/spec/16-serial.md`'s `[LOG] seq=12 t=34567 type=armed src=system
detail=baseline=200` form is unchanged, and no asserted line in
`test/scenarios/persist.test.yaml`, `test/scenarios/lidar.test.yaml` or any
`docs/manual-tests/*.md` row changes — verify by reasoning: no current caller passes `"`, `\`,
`\n` or `\r`, so the escaper is a no-op on all of them. Do not alter the format string itself.

### 3 (major) — `docs/manual-tests/T06-web-api.md:7` states the opposite of the truth

It still reads: ``Firmware: default build (`-DDEBUG_CMDS` on, from `platformio.ini`)``. False since
`27fbd7e` — the default/release env no longer defines it. T06's manual test drives the device over
HTTP only and uses no `!` command, so `pio run` at `:12` is genuinely the right build; only the
parenthetical is wrong. The user is queued to run this doc next.

Fix: replace that parenthetical with ``release build (`pio run`, env `esp32-s3`) — no
`-DDEBUG_CMDS` needed; this test drives the device over HTTP only``. Change nothing else in that
file.

**Acceptance check:** no file under `docs/manual-tests/` claims `-DDEBUG_CMDS` is on in the default
build. Confirm with `grep -rn "DEBUG_CMDS" docs/manual-tests/`.

### 4 (minor) — escape buffers are jointly larger than the line buffer

`src/event_log.cpp:55` sizes `esc_type[48]`, `esc_src[16]`, `esc_detail[96]` — 160 bytes of content
— and `:60-63` formats them into `char line[160]`, of which only 92 bytes are available (47 bytes
of literal template plus up to 10 digits of `seq` and 10 of `t`). A long `detail` is truncated
mid-string, producing a line with no closing `"` or `}`. `EventLog::tail()` returns raw lines and
T06's `GET /api/log` splices them straight into `{"entries":[...]}`, so one truncated line makes
the whole API response invalid JSON. Pre-existing and latent (the longest detail in the tree is
18 chars), but the fix's buffer sizes now endorse a 95-char detail.

Fix, pick one and be consistent: either enlarge the output (`char line[256]`), or clamp the inputs
(`esc_detail[64]`, `esc_type[24]`, leaving `esc_src[16]`) so truncation becomes a documented field
limit instead of a malformed line. Either way, state the resulting `detail` length limit in the
`append()` comment in `src/event_log.h`.

**Acceptance check:** worst-case length — 47 literal + 10 + 10 + the three buffer capacities — fits
within `sizeof(line)`. Write that sum in a comment next to the declaration so the next person can
re-check it.

### 5 (minor) — only `\n`/`\r` are stripped, not the other control characters

`src/event_log.cpp:21`: `if (c == '\n' || c == '\r') continue;`. Every other C0 byte (`\t`, `\b`,
`\f`, `0x01`-`0x1F`, `0x7F`) passes through verbatim, and RFC 8259 requires `U+0000`-`U+001F` to be
escaped inside a JSON string. The dangerous part (record injection) is already closed; this is the
strict-parser part, and T08's planned pytest will use `json.loads`.

Fix, one changed condition in the same helper:
`if ((unsigned char)c < 0x20 || (unsigned char)c == 0x7F) continue;`

**Acceptance check:** `escapeJson` drops every byte below `0x20` and `0x7F`, still escapes `"` and
`\`, and remains bounds-safe (the `w + 1 < out_size` loop guard and the `w + 2 >= out_size` break
must both stay).

### 6 (minor) — the flood oracle is still an exact-equality assertion

`docs/manual-tests/T05-persist.md:32-33`. The number is now provably right (after `!clearlog` the
pre-flood count is 0, and 600 appends against a "trim 100 when count > 500" rule land on exactly
500). But any unrelated `[LOG]` entry between step 8 and step 9 shifts it to 401-499, and that is
likelier than it was, because T06 has since added `main.cpp` logging for every state transition and
every web request.

Fix: add one sentence to step 9 — if any `[LOG]` line other than the flood's own appears between
steps 8 and 9, repeat step 8 first, because the expected 500 assumes an empty log at the start of
the flood. While in the file, fix the stale Setup line at `:18` ("steps 5-9 require typing a line"
— after the renumbering it is steps 4-11).

**Acceptance check:** step 9 states its precondition, and the Setup step-range matches the table.

### 7 (minor) — bare `pio run` no longer compiles the debug branch

`platformio.ini:12` keeps `default_envs = esp32-s3`, so the `pio run` in `CLAUDE.md`, in every
task's Done-when, and in `docs/spec/17-acceptance.md`'s A13 no longer builds the `DEBUG_CMDS`
branch at all. About 60 lines of `handleDebugLine()` in `src/main.cpp` are now outside the standard
build and can break unnoticed; the breakage would surface only when a user runs a manual test.

Fix: `default_envs = esp32-s3, esp32-s3-debug`. (`CLAUDE.md` is outside your file list, so changing
the documented command is not an option — this is.) Note the ~17 s added build time in the
`PROGRESS.md` Decisions entry.

**Acceptance check:** `pio run` builds both ESP32 envs and both report SUCCESS. `env:native` must
not be added to `default_envs`.

### 8 (minor) — fix bookkeeping is incomplete

`PROGRESS.md`: the T05 row reads `done` with commit `20b141c` (the **pre-fix** commit) instead of
`27fbd7e`; the Review log's T05 Fix status cell says `fixed (3 of 3), commit (T05-fix below)` — a
placeholder that never received its hash; there is no T05-fix handoff note; and no `T05-fixed` tag
exists, although `T03-fixed` and `T04-fixed` do.

Fix: put the real hashes in both cells (`27fbd7e` for the first fix pass, plus your new commit),
add the three-line T05-fix handoff note at the end of the Handoff notes section, and add a Review
log row for this re-review: `| T05 re-review (2026-11-28) | FAIL | 1 / 2 / 5 | <your fix status> |`.

**Acceptance check:** no placeholder text remains in the Review log, and the T05 row's commit column
names a commit that actually contains the fixes.

## Commands to run

```sh
pio run 2>&1 | tail -40                      # after finding 7, this builds both ESP32 envs
pio run -e esp32-s3-debug 2>&1 | tail -40    # must also pass standalone
pio test -e native 2>&1 | tail -40           # must stay 39/39
wokwi-cli lint                               # expect the 2 pre-existing infos, nothing new
```

All must pass. For reference, the state before your changes was: `esp32-s3` SUCCESS (RAM 16.4%,
flash 30.7%), `esp32-s3-debug` SUCCESS (flash 30.8%), native 39/39. The debug build emits
ArduinoJson `containsKey()` deprecation warnings from `src/web_api.cpp` — those are pre-existing
T06 noise, not yours; leave them alone.

If build output runs long or a step fails, use the `log-reader` subagent rather than pasting it.

## When you are done

1. `PROGRESS.md` updated per finding 8, with a Decisions line for anything you did differently from
   the suggestions above (say which, and why).
2. One commit, message exactly: `T05-fix: <summary>` (one line, e.g.
   `T05-fix: point manual test at the debug build, escape the serial LOG line, build both envs`).
3. Then `git tag T05-fixed`. Never `git push`. Never commit `.pio/`, `.wokwi/` or `*.wasm`.
4. Final answer: 5 lines max — which findings are fixed, which are not, and what is next.
