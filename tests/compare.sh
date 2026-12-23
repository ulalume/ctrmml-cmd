#!/bin/bash
# Compares what a command prints with a file.
#   compare.sh <expected> <command> [<argument>...]
# With UPDATE=1 in the environment it writes the file instead.
set -uo pipefail
expected="$1"
shift
if [ -n "${UPDATE:-}" ]; then
	"$@" >"$expected"
else
	"$@" | diff -u "$expected" -
fi
