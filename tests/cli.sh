#!/bin/bash
# Runs the commands of cli.expected in a copy of the fixtures and prints them with their output,
# their exit codes and the files they write.
#   cli.sh <ctrmml-cmd>
set -u
# The order of the files that a command writes depends on the locale.
export LC_ALL=C
tests="$(cd "$(dirname "$0")" && pwd)"
cmd="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
work="$(mktemp -d)"
trap 'rm -r "$work"' EXIT
cp -R "$tests/fixtures" "$work/fixtures"
commands="$(grep '^\$ ' "$tests/cli.expected")"
cd "$work/fixtures" || exit 2

while IFS= read -r line; do
	echo "$line"
	eval "\"$cmd\" ${line#\$ ctrmml-cmd}" </dev/null >"$work/out" 2>"$work/err"
	code=$?
	sed "s|$(pwd -P)|<dir>|g; s|$PWD|<dir>|g" "$work/out"
	sed "s|$(pwd -P)|<dir>|g; s|$PWD|<dir>|g; s/^/stderr: /" "$work/err"
	[ $code = 0 ] || echo "exit code $code"
	for file in out*; do
		# Rendered audio and the date in a VGM file may differ between machines.
		case "$file" in
			"out*") ;;
			*.vgm | *.wav) echo "wrote $file" ;;
			*) echo "wrote $file: cksum $(cksum <"$file")" ;;
		esac
	done
	rm -f out*
done <<<"$commands"
