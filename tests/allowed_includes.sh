#!/bin/bash
# Fails if a source is in, or includes a file from, a directory that is not
# allowed. Files of the system are.
#   allowed_includes.sh <compiler> <include directories> <allowed directories> <source>...
# Semicolons separate the directories.
set -euo pipefail
compiler="$1"
IFS=';' read -ra include_dirs <<<"$2"
IFS=';' read -ra allowed_dirs <<<"$3"
shift 3

rules="$("$compiler" -x c++ -std=c++17 "${include_dirs[@]/#/-I}" -MM "$@")"
# Without the targets of the rules, and a file that Apple's clang adds.
files="$(tr -s ' \\\n' '\n' <<<"$rules" | sed '/^$/d; /:$/d; /\/SDKSettings\.json$/d' | sort -u)"
for source in "$@"; do
	grep -qxF -- "$source" <<<"$files"
done

result=0
while IFS= read -r file; do
	dir="$(cd "$(dirname "$file")" && pwd -P)"
	for allowed in "${allowed_dirs[@]}"; do
		[ "$dir" != "$(cd "$allowed" && pwd -P)" ] || continue 2
	done
	echo "not allowed: $file" >&2
	result=1
done <<<"$files"
exit $result
