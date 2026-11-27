#!/usr/bin/env bash
# usage: _front.sh <task-file> <key>  -> prints the frontmatter value
sed -n '/^---$/,/^---$/p' "$1" | grep -m1 "^$2:" | sed -E "s/^$2: *//"
