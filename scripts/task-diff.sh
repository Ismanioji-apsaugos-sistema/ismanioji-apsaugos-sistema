#!/usr/bin/env bash
# Print the change set of one task for review: commit list, stat, and a capped diff of the files in `touches:`.
set -euo pipefail
id="${1:?usage: task-diff.sh T03|FINAL}"
cd "$(dirname "$0")/.."
if [ "$id" = "FINAL" ]; then
  git log --oneline | head -40
  git diff --stat "$(git rev-list --max-parents=0 HEAD | tail -1)" HEAD | tail -40
  exit 0
fi
first=$(git log --grep="^$id" --reverse --format=%H | head -1 || true)
last=$(git log --grep="^$id" --format=%H | head -1 || true)
if [ -z "$first" ]; then echo "No commits found for $id (commit messages must start with '$id:')"; exit 1; fi
file="docs/tasks/$id.md"
touches=$(grep -m1 '^touches:' "$file" | sed -E 's/^touches: *\[//; s/\] *$//; s/, */ /g')
echo "== commits =="; git log --oneline "$first^..$last"
echo "== stat =="; git diff --stat "$first^" "$last" -- $touches | tail -30
echo "== diff (capped at 1500 lines) =="; git diff -U3 "$first^" "$last" -- $touches | head -1500
