#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin
tests=$(dirname "$0")
suite=${4:-imports}
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
mkdir "$temp/root"
cd "$temp/root"
while IFS='|' read -r key path code; do
  if [[ $3 != ON && $path != *.ts ]]; then continue; fi
  if [[ $key == aliases ]]; then
    # Promoted cases are checked by dag.aliases against the original IDs.
    case $path in
      alias.ts) variant=previous ;;
      callback.jsx) variant=callback ;;
      *) exit 1 ;;
    esac
    grep -Fxq "$variant|$path|$code" "$tests/aliases.data"
    continue
  fi
  printf '%b' "$code" >"$path"
  if [[ $key == reject ]]; then
    printf 'function prior(){}' >a.ts
    for mode in --tree --files --bases --resolve-method; do
      args=("$mode")
      if [[ $mode == --files ]]; then args+=(a.ts "$path"); fi
      if [[ $mode == --resolve-method ]]; then args+=(View render); fi
      status=0
      PATH=/nonexistent "$1" "${args[@]}" >"$temp/out" 2>"$temp/err" || status=$?
      [[ $status == 1 && ! -s "$temp/out" && $(cat "$temp/err") == 'source rejected' ]]
    done
    rm a.ts
    echo "rejected $path"
  else
    awk -v key="[$key]" '/^\[/{copy=($0==key);next}copy' "$tests/$suite.golden" >"$temp/expected"
    test -s "$temp/expected"
    args=("$path")
    if [[ $suite == parameters || $suite == aliases ]]; then args+=(--hex-signature); fi
    PATH=/nonexistent "$2" "${args[@]}" <"$path" >"$temp/shapes"
    PATH=/nonexistent "$1" --tree >"$temp/tree"
    PATH=/nonexistent "$1" --files "./$path" "$path" >"$temp/explicit"
    diff -u "$temp/tree" "$temp/explicit"
    cat "$temp/shapes" "$temp/tree" >"$temp/out"
    diff -u "$temp/expected" "$temp/out"
    echo "matched $key"
  fi
  rm "$path"
done <"$tests/$suite.data"
