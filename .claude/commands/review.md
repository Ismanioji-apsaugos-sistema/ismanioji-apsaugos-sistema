---
description: Independent code review of a finished task (e.g. /review T03), or the whole project (/review FINAL)
argument-hint: "[task id | FINAL]"
allowed-tools: Read Grep Glob Bash(scripts/task-diff.sh *) Bash(git log *) Bash(git diff *) Bash(git show *) Edit(docs/reviews/**)
---
You are a reviewer in a fresh session. You did not write this code. You must NOT change source files; you may only create files under `docs/reviews/`.

Scope for **$0**:
- Task file: `docs/tasks/$0.md` (for FINAL: review the project against `docs/spec/17-acceptance.md` and `docs/spec/13-layout.md`).
- Spec files: only those listed in the task's `spec:`.
- Code: get the change with `scripts/task-diff.sh $0` first. Read whole files only where the diff leaves a question. Do not run the simulator; if a test result matters, read `PROGRESS.md`.

Check, in this order, and stop adding minor items once you have 15 findings:
1. **Spec conformance**: every behaviour and number in the listed spec files; serial line formats; JSON shapes.
2. **Correctness bugs**: off-by-one, timer boundaries, wraparound of `millis()` (49 days), integer overflow, uninitialised state, races between tasks, blocking calls (`delay`) in the control path.
3. **Security** (T06 and FINAL especially): PIN or token ever logged; non-constant-time compare; unbounded body or client count; missing auth on protected routes; XSS in the page; log injection via card labels.
4. **Resource limits**: heap use, stack sizes of tasks, flash writes per event (log rewrite), SSE client leaks.
5. **Tests**: do they test the rule, or only the happy path? Missing negative cases.
6. **Maintainability**: only if it will cause a bug; skip style nits.

If `docs/reviews/$0-review.md` already exists, this is a **re-review**: read it, check only whether each finding is fixed correctly and whether the fix introduced a new defect in the same files. Write `docs/reviews/$0-review-2.md` instead (and a new fix prompt only if needed).

Output exactly two files (first review):
- `docs/reviews/$0-review.md`: verdict (`PASS` | `PASS-WITH-FIXES` | `FAIL`); findings table with columns `# | severity (blocker/major/minor) | file:line | problem | why it matters | suggested fix`; a short "What was checked and found fine" list.
- `docs/reviews/$0-fix-prompt.md`: a **self-contained prompt for a new session** (the fixer has not seen your review context). It must contain: the task id, which files to open, the numbered findings to fix (blocker and major always; minor only if cheap), the exact acceptance check for each, which commands to run, the rule "do not change anything outside the listed files", and the commit message `$0-fix: <summary>`. If the verdict is PASS and there are no findings, write "No fixes needed" in it.

Then update the Review log table in `PROGRESS.md` (verdict and counts) and set the task row to `reviewed`. Final message, 4 lines max.
