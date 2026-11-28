You are fixing findings from an independent review of task T04 (feedback + hardware integration) in this ESP32-S3/Wokwi project. You have not seen the review conversation — everything you need is below. Read `CLAUDE.md` first for project rules (token discipline, serial-line exactness, PIN/secret handling, commit conventions).

## Files you may touch
Only: `src/main.cpp`, `src/feedback.h`, `src/feedback.cpp`, `PROGRESS.md`.
Do **not** touch `src/state_machine.h`, `src/state_machine.cpp`, `src/nfc_reader.*`, or any spec file. If a fix seems to require changing `state_machine.*`, stop and log it in `PROGRESS.md` Blockers instead — don't do it.

## Findings to fix

### #1 (major, required) — stale/misleading trigger distance on a fault-driven ALARM
`src/main.cpp:114-137` and `src/feedback.cpp:273-276` (line numbers from the pre-fix diff; re-find by searching for `g_trip_cm` and the `case State::Alarm:` block in `renderOled`).

**Problem:** `g_trip_cm` is only updated when `Armed->EntryDelay` is a measured trip (`Effect::fault == false`). When `EntryDelay` was entered via a sensor fault instead (`Effect::fault == true`, from `StateMachine::handleFault`), and then times out into `ALARM`, the OLED's ALARM screen (`trig=%ucm`, spec `docs/spec/05-feedback.md`'s "trigger distance") shows the stale value from whatever the previous *real* trip was (or `0` on first boot) — not an indication that this alarm has no real measured trigger.

**Fix:**
1. In `main.cpp`, add a file-scope `bool g_entry_was_fault = false;` next to the other `g_*` state (near `g_trip_cm`).
2. In `applyEffects`, in the `Effect::SetState` branch where `e.to_state == State::EntryDelay`: set `g_entry_was_fault = e.fault;` (currently it only branches on `e.fault` to choose the serial suffix and whether to update `g_trip_cm` — add the flag set in both branches of that `if`).
3. Pass this flag through to `Feedback`: add a `bool entry_was_fault = false;` field to `FeedbackInfo` (`feedback.h`), set it from `g_entry_was_fault` where `FeedbackInfo info;` is built in `loop()`.
4. In `Feedback::renderOled`'s `case State::Alarm:` (`feedback.cpp`), when `info.entry_was_fault` is true, print something that doesn't claim a measured distance — e.g. `strncpy(line1, "!! ALARM !!", ...); snprintf(line2, sizeof(line2), "FAULT");` instead of `trig=%ucm`. When false, keep the existing `trig=%ucm` behaviour unchanged.

**Acceptance check:** read the modified `renderOled` and `applyEffects` and confirm: (a) a normal measured-trip alarm still shows `trig=<d>cm` exactly as before (no regression — diff this against the pre-fix behavior), (b) a fault-driven alarm (reachable via `Input::Fault` while `Armed`) shows the fault indicator instead of a stale/zero distance. There is no scripted way to drive this in `pio test -e native` (that suite only covers `state_machine.cpp`, which is out of scope here) — a manual read-through of the logic is the acceptance bar; do not add a fault path to the smoke scenario unless it's trivial.

### #2 (minor, cheap — do if low-risk) — core assignment note
`src/main.cpp` near `xTaskCreatePinnedToCore(sensingTask, "sensing", 4096, nullptr, 1, nullptr, 1);`.

**Problem:** `sensingTask` is pinned to core 1; Arduino's own `loop()` task (which now runs `StateMachine::handle()`/`Feedback::apply()`) also defaults to core 1, so sensing and the event-consuming loop currently share a core, which isn't the two-core split `docs/spec/09-architecture.md` implies (sensing+NFC on core 1, other work on core 0).

**Fix (cheap — docs only, no behaviour change):** add a one-line comment above the `xTaskCreatePinnedToCore` call noting that `loop()` also runs on core 1 by default and that this should be revisited when T06 adds the web server (which spec 09 puts on core 0), and add a one-line note to `PROGRESS.md`'s Decisions log. Do not attempt to repin Arduino's `loopTask` — that requires `sdkconfig`/build-flag changes outside `touches:`.

**Acceptance check:** comment and `PROGRESS.md` line exist; no functional code changed.

### #3 (minor, cheap — do if low-risk) — unchecked `xQueueSend` return value
`src/main.cpp`, all four `xQueueSend(sensor_queue, &ev, 0)` call sites in `sensingTask`.

**Problem:** return value is discarded; under backpressure (queue full), events — most importantly `Range` samples that drive ARMED trip detection — are silently dropped with no trace.

**Fix:** add a simple dropped-event counter (e.g. `uint32_t g_dropped_events = 0;` incremented when `xQueueSend(...) != pdTRUE`), and surface it somewhere cheap — e.g. folded into an existing periodic line, or just tracked for now with a `// TODO` style note is not acceptable per project no-comments-without-reason rule, so prefer an actual counter even if nothing reads it yet, OR skip this finding entirely if you judge the counter adds no real value yet — minor findings are optional, skip if not cheap/clean.

## Commands to run after fixing
- `pio run 2>&1 | tail -40` — must pass.
- `pio test -e native 2>&1 | tail -40` — must still show the full suite passing (T04's changes don't touch `state_machine.cpp`, so this should be unaffected).
- Do not attempt `wokwi-cli . --scenario ...` — unavailable on this plan (see `PROGRESS.md` "Environment constraints"). If you touch `docs/manual-tests/T04-smoke.md` for any reason, it stays marked `unverified`.

## Rules
- Do not change anything outside `src/main.cpp`, `src/feedback.h`, `src/feedback.cpp`, `PROGRESS.md`.
- Do not modify `state_machine.*` behaviour — if you think you need to, stop and log it as a Blocker in `PROGRESS.md` instead.
- No PIN/secret ever printed to serial (not touched by this fix, just don't introduce one).
- Serial line formats in `docs/spec/16-serial.md` must stay byte-exact — this fix only touches the OLED, not serial output, so there should be no serial line changes at all.

## Commit
One commit: `T04-fix: <summary>` (fill in the summary to match what you actually changed — e.g. `T04-fix: show fault indicator instead of stale trigger distance on fault-driven alarm`). Update the `PROGRESS.md` Review log row's "Fix status" column and record the commit hash, same convention as prior `Txx-fix` commits in this repo.
