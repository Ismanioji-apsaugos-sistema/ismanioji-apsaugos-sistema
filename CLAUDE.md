# Project: NFC security system (ESP32-S3, Wokwi simulation)

Spec index: `SPEC.md`. Status tracker: `PROGRESS.md`. Your task file: `docs/tasks/<ID>.md`.

## How to work (token discipline)
- One task per session. Read ONLY the task file, then ONLY the spec files it lists. Never open all of `docs/spec/`.
- Use Grep with a pattern, or Read with offset/limit, instead of reading whole files over ~150 lines.
- Build and test output: always `2>&1 | tail -40`. On failure, grep for `error|FAIL|warning` first, then read around the hit.
- Do not read `.pio/build`, `.platformio`, `.wokwi`, `*.wasm`, `*.vcd`, `*.elf`, `*.bin` (denied in settings). Library sources in `.pio/libdeps/` may be read with Grep only.
- No web access unless the task file lists a URL. Fetch through the `doc-fetcher` subagent with a narrow question ("extract only X"). Never fetch a whole docs site. Do not use WebSearch unless a URL is dead.
- Do not narrate steps, restate the spec, or print whole files back. Final answer: 5 lines max (done / not done / next).
- Edit only files listed under `touches:` in the task file. Need another file? Stop and log it in `PROGRESS.md` under Blockers.
- Do not invent Wokwi APIs. If a doc page is marked "unverified" in the spec, read it before coding.

## Subagents are mandatory above these thresholds
Defined in `.claude/agents/`. Their answers are short digests, so always ask for `path:line` evidence and verify anything you will build on.
- External URL from a task file: **always** `doc-fetcher` (pass the URL and the exact question). Never `WebFetch` in the main chat.
- Searching the repo or library sources needing more than 3 greps or 2 file reads: `repo-scout`.
- Build, test or simulation output that may exceed 40 lines, or any failing scenario: `log-reader`.
- Below those thresholds, do it directly (a subagent costs more for a one-file lookup).
- Reviewers: do not use `repo-scout` for the diff itself; read the diff directly so findings are first-hand.

## Anything that needs a running simulation = a manual test doc
The headless simulator cannot run here (no CI token), so a `.test.yaml` scenario is never evidence of anything on its own. Whenever a task's checklist needs a running sim:
1. Write the `.test.yaml` as usual if the task lists one under `touches:` — it stays the machine-readable spec for T08 and for a future paid run — and validate it (`wokwi-cli lint`).
2. **Also write `docs/manual-tests/<ID>-<name>.md`**, which is the version that actually gets verified. Template: `docs/manual-tests/T02-lidar.md`. It must contain: a `Setup` section (which build, how to start the sim), a numbered **table of one action per row with the exact serial line to expect**, a line per row saying what it proves, and a `Result` section with `Status: unverified` until the user fills it in.
3. Then ask the user to run it in the VS Code Wokwi simulator and paste the serial output. Record `PASS`/`FAIL` in both that file and `PROGRESS.md`.
Never report a sim-dependent checklist item as passing on the strength of a scenario file you could not run — say "unverified, manual test doc written".

## Definition of finished (per task)
1. Task's checklist ticked, build passes (`pio run`), listed tests pass. Sim-dependent items: manual test doc written (see above) and marked unverified, or `PASS` pasted by the user.
2. `PROGRESS.md` row updated (status, date, commit) and a 3-line handoff note added.
3. One commit per task starting with `Txx:`; then `git tag Txx-done`.
4. If the task file says `review: full` or `review: lite`, stop after the commit and say "READY FOR REVIEW". Do not review your own work.

## Rules that never change
- Architecture and interfaces: `docs/spec/13-layout.md`. The state machine never touches hardware.
- Serial log lines must match `docs/spec/16-serial.md` exactly (tests depend on them).
- Never commit `.pio/`, `.wokwi/`, `*.wasm`. Never `git push`.
- PIN is never logged. Secrets/tokens are never printed to serial.

## Commands
- Build: `pio run 2>&1 | tail -40`
- Host unit tests: `pio test -e native 2>&1 | tail -40`
- Lint diagram: `wokwi-cli lint`
- Headless sim: `wokwi-cli . --timeout 20000 --scenario test/scenarios/<name>.test.yaml 2>&1 | tail -40`
  **Unavailable in this project** — free Wokwi plan, no CI token, so this always returns `API Error: Unauthorized`. Do not retry or hunt for a token. See "Environment constraints" in `PROGRESS.md`.
- Dev shell: `nix develop` (first run: `wokwi-install`; needs `WOKWI_CLI_TOKEN`)
