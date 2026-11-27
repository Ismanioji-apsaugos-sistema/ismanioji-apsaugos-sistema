#!/usr/bin/env bash
# Start a fresh Claude session for a task with the model/effort that the task file asks for.
set -euo pipefail
id="${1:?usage: run-task.sh T03}"
cd "$(dirname "$0")/.."
f="docs/tasks/$id.md"; [ -f "$f" ] || { echo "no $f"; exit 1; }
model=$(scripts/_front.sh "$f" model); effort=$(scripts/_front.sh "$f" effort)
deps=$(scripts/_front.sh "$f" depends | tr -d '[] ' | tr ',' ' ')
for d in $deps; do git rev-parse -q --verify "refs/tags/$d-done" >/dev/null || echo "WARNING: dependency $d has no $d-done tag"; done
echo "Starting $id with model=$model effort=$effort"
exec claude --model "$model" --effort "$effort" "/task $id"
