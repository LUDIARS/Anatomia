#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin
tests=$(dirname "$0")
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
mkdir "$temp/root"
cd "$temp/root"
suite=${3:-methods}
paths=()
if [[ $suite == nested ]]; then
  cat "$tests/nested.data" >"$temp/data"
  sed -n 's/^moved|/ok|/p' "$tests/methods.data" >>"$temp/data"
else
  grep -v '^moved|' "$tests/methods.data" >"$temp/data"
fi
while IFS='|' read -r policy path code; do
  printf '%b' "$code" >"$path"
  if [[ $policy == ok ]]; then
    paths=("$path" "${paths[@]}")
    PATH=/nonexistent "$2" "$path" <"$path" >>"$temp/shapes"
  else
    status=0
    PATH=/nonexistent "$1" --tree >"$temp/out" 2>"$temp/err" || status=$?
    [[ $status == 1 && ! -s "$temp/out" && $(cat "$temp/err") == 'source rejected' ]]
    echo "rejected $path"
    rm "$path"
  fi
done <"$temp/data"
sed -n '/^\[shapes\]$/,/^\[legacy\]$/{ /^\[/!p; }' "$tests/$suite.golden" >"$temp/expected"
test -s "$temp/expected"
diff -u "$temp/expected" "$temp/shapes"
sed -n '/^\[report\]$/,/^\[shapes\]$/{ /^\[/!p; }' "$tests/$suite.golden" >"$temp/expected"
PATH=/nonexistent "$1" --tree >"$temp/out"
diff -u "$temp/expected" "$temp/out"
PATH=/nonexistent "$1" --files "${paths[@]}" a.ts >"$temp/out"
diff -u "$temp/expected" "$temp/out"
echo "matched $(wc -l <"$temp/shapes") normalized shapes, tree and reversed selection"
