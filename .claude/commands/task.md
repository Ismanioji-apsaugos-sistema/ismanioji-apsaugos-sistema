---
description: Execute one project task (e.g. /task T03) following the task file
argument-hint: "[task id, e.g. T03]"
---
You are executing task **$0** in a fresh session.

1. Read `CLAUDE.md` rules (already loaded) and `docs/tasks/$0.md`. Read ONLY the spec files its `spec:` list names. Do not read other spec files.
2. Read the Progress table row for $0 and the last 3 handoff notes in `PROGRESS.md` (use Grep/offset; do not read the whole file if long). Verify every task in `depends:` is `done` or `reviewed`/`built` with a git tag `Txx-done`; if not, stop and say which one is missing.
3. Set the $0 row to `doing`.
4. Do the task. Use only the external URLs the task file lists, with narrow WebFetch prompts. Edit only files in `touches:`.
5. Run the checks in "Done when". Fix failures. If you are stuck after two real attempts at the same problem, stop, write it under Blockers in `PROGRESS.md`, and report. Do not guess around a failing test.
6. Commit as `$0: <summary>`, tag `$0-done`.
7. Update `PROGRESS.md`: status `built` if the task has `review: full|lite`, otherwise `done`; commit hash; date; and a 3-line handoff note (what exists, what to know, what is next).
8. Final message, 5 lines max: done/not done, commit, review needed (yes/no and which kind), next task id.
