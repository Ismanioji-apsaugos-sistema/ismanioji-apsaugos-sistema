# T03-fix: apply the review findings for the state machine

You are fixing review findings for **task T03** (pure, hardware-free `StateMachine` + host unit tests) in the NFC security system repo. You did not write this code and you have not seen the review discussion — everything you need is below.

## Files you may open and edit

- `src/state_machine.h`
- `src/state_machine.cpp`
- `test/test_state_machine/test_state_machine.cpp`  ← note the path; it is **not** `test/unit/…`
- `docs/tasks/T03.md` (one line only, finding 11)
- `PROGRESS.md` (status row, review log, handoff note, Decisions/Blockers entries)

**Do not change anything outside these files.** In particular do not touch `src/config.h`, `src/range_sensor.h`, `src/main.cpp`, any file under `docs/spec/`, or `platformio.ini`. Several findings below deliberately ask you to *log* an owed change in `PROGRESS.md` rather than make it, because the file is outside this task's scope.

Read for context first (do not edit): `src/config.h`, `docs/spec/03-states.md`, `docs/spec/04-params.md`, `docs/spec/16-serial.md`, `docs/spec/17-acceptance.md`.

## Findings to fix

### 1. (major) EXIT_DELAY timer breaks across the `millis()` wrap

`src/state_machine.cpp:22` stores an absolute deadline (`exit_deadline_ms_ = now_ms + EXIT_DELAY_S * 1000`) and `:59` compares `now_ms < exit_deadline_ms_`. Near the 32-bit `millis()` wrap the deadline wraps to a small number and the first tick already satisfies it. Observed today: arming at `now_ms = 0xFFFFF000` returns the machine to DISARMED with a spurious `sensor_fault` 200 ms after the arm command, instead of arming 20 s later. `exit_grace_deadline_ms_` (`:68`, `:72`) has the same defect. The ENTRY_DELAY path at `:113` is already correct and is the pattern to copy.

Fix: compare elapsed time, never instants. Use the `state_entered_ms_` that `enterState` already maintains and test `in.now_ms - state_entered_ms_ >= (uint32_t)EXIT_DELAY_S * 1000`. Replace the `exit_grace_deadline_ms_` field with a `bool grace_started_` plus an elapsed test against `(uint32_t)EXIT_DELAY_S * 1000 + EXIT_GRACE_MS`. Remove `exit_deadline_ms_` and `exit_grace_deadline_ms_` from the header once unused.

**Acceptance check:** a new test arms at `now_ms = 0xFFFFF000`, feeds `BASELINE_SAMPLES` valid samples at 200 cm with wrapping timestamps, ticks at `0xFFFFF000 + 20000` (which wraps), and asserts the machine is ARMED with `baseline_cm == 200`. A second new test arms at `0xFFFFF000` and asserts that a tick 100 ms later produces **no** effects and leaves the state in `ExitDelay`.

### 2. (major) Disarm silences the buzzer only from ALARM

`src/state_machine.cpp:87-105` pushes `Beep{silence=true}` in the `State::Alarm` case only. But `docs/spec/05-feedback.md:8` has the buzzer at 4 beeps/s during ENTRY_DELAY and 1-2/s during EXIT_DELAY, and acceptance criterion A5 is "Valid tap during ENTRY_DELAY **or** ALARM returns to DISARMED **and silences the buzzer**".

Fix: emit `Beep{silence=true}` before the `SetState` on every disarm that leaves a beeping state — ALARM, ENTRY_DELAY and EXIT_DELAY. Do not emit it for the DISARMED no-op.

**Acceptance check:** new tests assert that a disarm from ENTRY_DELAY and a disarm from EXIT_DELAY each produce exactly two effects, `[0]` being `Effect::Beep` with `silence == true` and `[1]` being the `SetState` to `Disarmed`. The existing `test_alarm_disarm_returns_to_disarmed_and_silences` must still pass unchanged, and `test_disarm_in_disarmed_is_noop` must still see an empty vector.

### 3. (major) The ARMED fault path logs no `sensor_fault`

`handleFault` (`src/state_machine.cpp:149-155`) emits only the `SetState` with `fault = true`. The EXIT_DELAY refusal path (`:73-77`) does emit `Log{SensorFault}`. Acceptance criterion A11 requires `sensor_fault` to be logged. Worse, `src/range_sensor.h:28` documents `takeFaultEvent()` as existing "so the caller can log `sensor_fault` exactly once" — so as it stands T04 will log nothing on the ARMED half and log it **twice** on the EXIT_DELAY half, which A10 ("log has the right events in order") will catch.

Fix: emit `Log{SensorFault, t_ms = in.now_ms}` from `handleFault`, pushed **before** the `SetState` effect (same order as the EXIT_DELAY path). Then record in the `PROGRESS.md` handoff note that the state machine is the single owner of the `sensor_fault` log entry and that T04 must **not** log it from `RangeSensor::takeFaultEvent()` — `takeFaultEvent()` is only the trigger for `handle(Input::Fault, …)`.

**Acceptance check:** `test_armed_fault_input_transitions_to_entry_delay` is updated to expect 2 effects: `[0]` `Effect::Log` with `log_type == LogType::SensorFault` and `t_ms` equal to the input's `now_ms`, `[1]` the `SetState` `Armed->EntryDelay` with `fault == true`.

### 4. (major) The real A11 arming-refusal mechanism is untested

The two refusal tests (`test/test_state_machine/test_state_machine.cpp:374` and `:457`) feed only valid samples, or no samples at all. The actual A11 trigger is `fault=1` on the chip, which makes the driver emit a stream of `valid=false` samples — exercising the `if (in.r.valid)` gate at `src/state_machine.cpp:124` that no test touches. Deleting that guard today still leaves the suite green. The behaviour is correct; it just needs pinning.

Fix (tests only, no source change expected):
- A test that arms, feeds ~20 `valid=false` samples spread across the exit delay, ticks at the deadline and again after the grace window, and asserts `Log{SensorFault}` followed by `ExitDelay->Disarmed`.
- A test that feeds 4 valid samples plus many invalid ones, then ticks past the deadline and the grace, and asserts arming is still refused — proving invalid readings never pad the count to the minimum of 5.

**Acceptance check:** both tests fail if the `if (in.r.valid)` guard at `src/state_machine.cpp:124` is removed. Verify this by temporarily deleting the guard, running the suite, confirming a failure, then restoring it.

### 5. (major) The trip rule is never tested at its boundary, and `TRIP_MIN_CM` is never exercised

Every trip test uses baseline 200 (where the 15 % term, 30 cm, dominates `TRIP_MIN_CM`) and a tripping distance of 140 (diff 60 — double the threshold). So neither the strict `>` at `src/state_machine.cpp:137` nor the choice of `max()` at `:135` is pinned: changing `>` to `>=`, or `max` to `min`, or dropping `TRIP_MIN_CM` entirely, all keep the suite green.

Fix (tests only, no source change expected) — add:
- (a) baseline 200, `d = 170` (diff exactly 30 == threshold), five consecutive samples → stays ARMED, no effects.
- (b) baseline 200, `d = 169` (diff 31, one over), three consecutive samples → trips to ENTRY_DELAY with `trip_d_cm == 169`.
- (c) baseline 100, so the percentage term is 15 and `TRIP_MIN_CM = 20` is what applies: `d = 118` (diff 18) five samples → stays ARMED; then from a freshly armed machine, `d = 121` (diff 21) three samples → trips.

**Acceptance check:** (a) and (b) together fail if `>` becomes `>=` at `:137`; (c) fails if `max` becomes `min` at `:135`. Verify each mutation fails the suite, then restore.

### 6. (minor, cheap) `handle()` never clears `out`

`src/state_machine.cpp:163` appends to the caller's vector and the header (`src/state_machine.h:54`) does not say so. T04 will naturally hoist one vector out of its loop and then replay every earlier effect each iteration — duplicate `[STATE]`/`[LOG]` serial lines and repeated beeps.

Fix: call `out.clear()` as the first statement of `handle()`, and document the contract in a comment on the declaration in `state_machine.h`. No current test depends on accumulation.

**Acceptance check:** a new test calls `handle()` twice on the same non-empty vector and asserts the second call's result contains only that call's effects.

### 7. (minor, cheap) Grace window needs two calls, and its sentinel can collide

`src/state_machine.cpp:67-70` sets the grace deadline and `return`s without checking whether that deadline has already passed, so refusal always needs a second call; and `exit_grace_deadline_ms_ == 0` doubles as the "not set" sentinel, so a wrapped deadline of exactly 0 would re-arm the grace forever.

Fix: fall through instead of returning — set the grace marker, then evaluate expiry in the same call. The `bool grace_started_` from finding 1 removes the sentinel problem, so finding 1 and this one are one edit.

**Acceptance check:** `test_exit_delay_insufficient_samples_refused_after_grace` is updated so a **single** tick at `t = 26000` (past both the deadline and the grace) produces the `Log{SensorFault}` + `ExitDelay->Disarmed` pair. The two-tick path must keep working too.

### 8. (minor, cheap) Magic numbers `5` and `5000`

`src/state_machine.cpp:61` and `:68` hardcode the minimum sample count and the grace window, while every other behaviour constant lives in `config.h` per `docs/spec/15-config.md`. If `BASELINE_SAMPLES` were ever lowered below 5, `baseline_count_` (capped at `BASELINE_SAMPLES` by `:42`) could never reach 5 and arming would be refused permanently.

Fix: named constants at the top of `src/state_machine.cpp` — `BASELINE_MIN_SAMPLES = 5` and `EXIT_GRACE_MS = 5000` — each with a short comment citing T03 step 3 as their source, plus `static_assert(BASELINE_MIN_SAMPLES <= BASELINE_SAMPLES, …)`. `config.h` is outside this task's files, so additionally log in `PROGRESS.md` Blockers that these two belong in `config.h`/spec 15 eventually, alongside the pin consolidation already owed there.

**Acceptance check:** `grep -nE '\b(5000|>= 5)\b' src/state_machine.cpp` returns no behavioural literals, and the build still passes.

### 9. (minor) Decide whether learn mode is state-restricted

`handleLearn` (`src/state_machine.cpp:157-161`) emits `StartLearn` in every state, including ARMED, ENTRY_DELAY and ALARM; only the DISARMED case is tested. Spec 03 is silent and auth lives upstream in T06, so this is a decision to make explicitly rather than a bug.

Fix: choose one and make it visible. Either gate `Learn` to DISARMED (plus a test that `Learn` in ALARM emits nothing), or keep it unrestricted with a comment saying so plus a test documenting the intent. Record the choice and its reason in `PROGRESS.md` Decisions.

**Acceptance check:** a test exists for `Learn` in a non-DISARMED state, asserting whichever behaviour you chose, and `PROGRESS.md` states the reason.

### 10. (minor) A fault-driven trip has no spec-16 serial form — log it, don't invent it

`src/state_machine.cpp:154` sets `trip_d_cm = 0` with `fault = true`. `docs/spec/16-serial.md:9` defines only `[STATE] ARMED->ENTRY_DELAY src=sensor d=140`, so T04 would have to print a misleading `d=0`.

Fix: **do not edit any spec file.** Add a `PROGRESS.md` Decisions entry proposing the exact line (suggested: `[STATE] ARMED->ENTRY_DELAY src=sensor fault=1`, with no `d=` field) and add it to the list of spec-16 additions already owed from T02, so one future task closes all of them.

### 11. (minor) `touches:` in the task file points at the wrong test path

`docs/tasks/T03.md:11` names `test/unit/test_state_machine.cpp`, but the tests correctly live at `test/test_state_machine/test_state_machine.cpp` (PlatformIO only discovers `test/test_*/` directories). Because `scripts/task-diff.sh` builds its diff from `touches:`, `scripts/task-diff.sh T03` currently shows **zero test changes** — the main deliverable of this task is invisible to any reviewer using the tool.

Fix: correct the path in `docs/tasks/T03.md:11`. Also note in `PROGRESS.md` Blockers that the other task files should be checked for the same silent mismatch before T04.

### 12. (minor) The spec-13 interface drift is not in the owed list

`src/state_machine.h:24` adds a 6th `Input::Kind` member, `Fault`, extending what `docs/spec/13-layout.md:26` calls a fixed interface. The reasoning is logged in `PROGRESS.md` Decisions, but the owed spec-13 edit is missing from the "Next / owed" line, which lists only the pin consolidation, the spec-16 formats and the chip `garble` split. The addition itself is well argued — keep it.

Fix: add the spec-13 `Input::Kind` update to that owed-items line, together with finding 10's spec-16 line.

## Not to be fixed here

Review finding 6 of `docs/reviews/T03-review.md` (silent refusals, no "409-style result" effect) is **deferred**: adding an `Effect::Kind::Refused` touches a contract T06 has not yet been written against. Leave the code as is and add one line to `PROGRESS.md` Blockers saying T06 must either get a `Refused` effect or derive 409 from `state()` itself.

## Commands to run

```
pio test -e native 2>&1 | tail -40        # must pass; test count must be >= 25 (it is 28 today, expect ~40 after)
pio run 2>&1 | tail -40                   # esp32-s3 env must still build
grep -R "Arduino.h" src/state_machine.*   # must return nothing
```

For findings 4 and 5, also run the mutation checks described in their acceptance sections (temporarily break the guard / flip the operator, confirm the new tests fail, restore). Report the result in the handoff note.

If build or test output might exceed 40 lines or anything fails, use the `log-reader` subagent rather than dumping output.

## Finishing up

1. Update the `PROGRESS.md` T03 row to `done` with the new commit hash and today's date, set the Review log `Fix status` cell for the T03 row, and add the handoff-note and Decisions/Blockers entries that findings 3, 8, 9, 10, 11, 12 and the deferral ask for.
2. One commit, message exactly: `T03-fix: wrap-safe exit timer, A5 silence, A11 fault log, rule-boundary tests`
3. Do not `git push`. Do not re-tag `T03-done`.
