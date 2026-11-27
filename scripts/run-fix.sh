#!/usr/bin/env bash
# Start a fresh fixer session using fix_model/fix_effort from the task file.
set -euo pipefail
id="${1:?usage: run-fix.sh T03}"
cd "$(dirname "$0")/.."
f="docs/tasks/$id.md"
[ -f "docs/reviews/$id-fix-prompt.md" ] || { echo "no docs/reviews/$id-fix-prompt.md (run the review first)"; exit 1; }
model=$(scripts/_front.sh "$f" fix_model); effort=$(scripts/_front.sh "$f" fix_effort)
echo "Fixing $id with model=$model effort=$effort"
exec claude --model "$model" --effort "$effort" "/fix $id"
