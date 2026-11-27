#!/usr/bin/env bash
# Start a fresh reviewer session. full -> opus/high, lite -> sonnet/medium. FINAL -> opus/high.
set -euo pipefail
id="${1:?usage: run-review.sh T03|FINAL}"
cd "$(dirname "$0")/.."
if [ "$id" = "FINAL" ]; then kind=full; else
  kind=$(scripts/_front.sh "docs/tasks/$id.md" review)
fi
case "$kind" in
  full) model=opus; effort=high;;
  lite) model=sonnet; effort=medium;;
  *) echo "$id has review: $kind (nothing to review)"; exit 0;;
esac
echo "Reviewing $id ($kind) with model=$model effort=$effort"
exec claude --model "$model" --effort "$effort" "/review $id"
