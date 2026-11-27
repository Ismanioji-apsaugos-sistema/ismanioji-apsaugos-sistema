# Reviews

Reviews write here. Per task: `Txx-review.md` (findings) and `Txx-fix-prompt.md` (prompt for the fixing session).
Flow: `scripts/run-review.sh Txx` (new session) -> read the verdict -> `scripts/run-fix.sh Txx` (new session) -> if it says "re-review needed: yes", run `scripts/run-review.sh Txx` again and the reviewer only needs to confirm the findings (it will see the previous review file).
