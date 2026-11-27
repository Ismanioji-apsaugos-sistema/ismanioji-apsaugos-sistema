---
description: Apply the fixes from a review (e.g. /fix T03)
argument-hint: "[task id]"
---
You are fixing review findings for **$0** in a fresh session.

1. Read `docs/reviews/$0-fix-prompt.md` and follow it exactly. Read `docs/reviews/$0-review.md` only if a finding is unclear.
2. Touch only the files the fix prompt lists. For each finding: write or adjust a test first when the finding is a bug, then fix it.
3. Run the checks the fix prompt names (`pio run`, `pio test -e native`, scenarios) with output tailed to 40 lines.
4. If you disagree with a finding, do not silently skip it: add a line "DISPUTED #n: reason" to `docs/reviews/$0-review.md` and tell the user.
5. Commit `$0-fix: <summary>`, tag `$0-fixed`. Set the Review log "Fix status" to `fixed (n of m)` and the task row to `done` if all blocker and major findings are fixed, else `fixing`.
6. Final message, 4 lines max, ending with "re-review needed: yes/no". Say yes only if a blocker was fixed or a fix changed logic beyond the finding.
