# Prompts and run guide

Run every task, review and fix in a **new chat** (`claude` session) from the project root, inside `nix develop`. The scripts pick model and effort from the task file, so you don't have to remember them.

## Cheat sheet

| Step | Command | Model / effort | Why |
|---|---|---|---|
| Do a task | `scripts/run-task.sh T03` | from task file | |
| Review (full) | `scripts/run-review.sh T03` | opus / high | independent, security- and logic-critical code: T02, T03, T06, FINAL |
| Review (lite) | `scripts/run-review.sh T05` | sonnet / medium | plumbing code: T04, T05, T08 |
| Apply fixes | `scripts/run-fix.sh T03` | from `fix_model` | cheaper than reviewer; fix prompt is self-contained |
| Final | `scripts/run-review.sh FINAL` | opus / high | after T09 |

| Task | Model / effort | Review | Needs external docs |
|---|---|---|---|
| T00 env + smoke test | sonnet / medium | none | 3 raw files from the Wokwi example |
| T01 peripherals + UIDs | sonnet / medium | none | 4 Wokwi part pages |
| T02 LiDAR chip + driver | **opus / high** | **full** | chips-api (chip-json, timer), TF-Luna frame |
| T03 state machine + tests | sonnet / high | **full** | none |
| T04 integration, feedback | sonnet / medium | lite | none |
| T05 card store + log | sonnet / medium | lite | none |
| T06 web API + auth | sonnet / high | **full** | none (grep libdeps) |
| T07 web UI | sonnet / medium | none | none |
| T08 scenarios + REST tests | sonnet / medium | lite | Wokwi scenario syntax |
| T09 README + cleanup | sonnet / low | none | none |

Order: T00 -> (T01, T03 can run in parallel) -> T02 -> T04 -> T05 -> T06 -> T07 -> T08 -> T09 -> FINAL. Reviews can run while the next task starts, as long as the next task doesn't touch the reviewed files.

Subagents (`doc-fetcher`, `repo-scout`, `log-reader`, all in `.claude/agents/`) keep raw docs, search hits and logs out of the main chat; `CLAUDE.md` makes them mandatory above a size threshold. Run `/agents` once to confirm they loaded.

Rules of thumb for saving tokens: one task per chat; `/clear` or a new chat between tasks; paste prompts exactly (they name files, so the agent doesn't explore); never ask the agent to "look around the repo"; if a chat gets long, run `/handoff` and start a new one.

---

## P1: Start a task (if you don't use the script)
```
claude --model <model> --effort <effort>
> /task T03
```

## P2: Resume an interrupted task (context ran out, crash, next day)
```
/task T03
Resume: the task is already in `doing`. Read the last handoff note and `git status`/`git log --oneline -5` first. Do not redo finished checklist items; verify them with one command each, then continue.
```

## P3: Task is blocked or ambiguous
```
Stop. Do not guess. Write the problem under Blockers in PROGRESS.md: (1) what you tried, (2) the exact error or ambiguity, (3) the two options you see with a recommendation. Set the task to `blocked`, commit nothing else, and tell me in 5 lines.
```
Then answer in a new chat: `/task T03` plus "Decision: <your answer>. Add it to Decisions in PROGRESS.md first."

## P4: Review a task
`scripts/run-review.sh T03`, or manually: `claude --model opus --effort high`, then `/review T03`.

## P5: Apply review fixes
`scripts/run-fix.sh T03`, or: `claude --model sonnet --effort high`, then `/fix T03`.
Fix prompt is in `docs/reviews/T03-fix-prompt.md`. You can also paste it directly into a new session.

## P6: Re-review after fixes (only if the fixer said "re-review needed: yes")
`scripts/run-review.sh T03` again. The reviewer sees the first review exists and only verifies the fixes.

## P7: The spec changes
```
claude --model sonnet --effort medium
> The spec must change: <one sentence>. Edit only the affected file(s) in docs/spec/. Then list which task files in docs/tasks/ mention those spec files and which done tasks are affected (compare with PROGRESS.md). For each affected task that is already done, append a short "Rework" item to its Blockers entry in PROGRESS.md. Do not change any source code. Reply with at most 8 lines.
```

## P8: Smoke test FAILED (the ESP32 cannot serve HTTP on the free license)
```
claude --model opus --effort high
> T00 smoke test result is FAIL: <paste the error or what you saw>. The fallback in docs/spec/11-risks.md applies: a host-side web server talks to the ESP32 over RFC2217 serial (rfc2217ServerPort=4000 in wokwi.toml). Do not write code. Produce: (1) a revised version of docs/spec/07-web-api.md describing the same endpoints served by a Python host process (`host/server.py`, FastAPI or aiohttp, stdlib preferred) with a line protocol over serial (JSON lines, define the commands and replies), (2) replacement task files T06.md and T07.md (T06 = ESP32 serial protocol + host server, T07 = UI page served by the host), (3) updated rows in PROGRESS.md. Keep every other task file unchanged. Update docs/spec/13-layout.md only for the new files. Reply in 8 lines.
```

## P9: Wokwi chip API does not work as documented
```
Stop coding. Write the findings to PROGRESS.md Blockers: the exact doc page and sentence you relied on, the code you ran, the observed behaviour. Then switch to the fallback: use the HC-SR04 (`-DRANGE_SENSOR_HCSR04`) behind the RangeSensor interface, finish the task with that, and record the decision in PROGRESS.md Decisions ("LiDAR chip deferred: <reason>"). Keep the chip source in `chips/` marked WIP.
```

## P10: Context is getting long
`/handoff`, then start a new chat with `/task <id>`. Do not use `/compact` on a task that has uncommitted edits unless you have committed first.

## P11: A simulation or test fails and you don't know why
```
/task <id>
Debug only: scenario `<name>` fails. Run it once with `2>&1 | tail -60`. Then `grep -n "error\|FAIL\|expected" ` the output. State your hypothesis in one sentence before touching any file. Make the smallest change, re-run once. Max 3 iterations, then stop and write the Blocker.
```

## P12: Check a review finding you disagree with
```
claude --model sonnet --effort medium
> Read docs/reviews/<id>-review.md finding #<n> and the code it cites. Say in 5 lines whether it is correct, with the line numbers that prove it. Do not change code.
```

## P13: Add a new requirement after everything is done
Use P7 first (spec), then create a new task file by copying the closest existing one (`docs/tasks/T05.md` is a good template), give it ID `T10`, set model/effort per the cheat sheet, add a row to PROGRESS.md.

## P14: Final acceptance
Run `scripts/run-tests.sh` (from T08). Then `scripts/run-review.sh FINAL`. After the fix session, do the human checks: A12 (visual), A1 in a browser, and the README from a clean clone.

---

## Where reviews are required, and why

| When | Review | Reason |
|---|---|---|
| After T02 | full (opus) | Beta chip API, binary protocol parsing, resync bugs are subtle |
| After T03 | full (opus) | Every other task relies on the state machine; timing boundaries |
| After T04, T05, T08 | lite (sonnet) | Plumbing, limited blast radius |
| After T06 | full (opus) | Auth, PIN handling, input limits: the only security-relevant code |
| After T09 | FINAL (opus) | Spec conformance and acceptance across modules, diff-based |
No review for T00, T01, T07, T09: errors there show up immediately in the simulator or tests.
