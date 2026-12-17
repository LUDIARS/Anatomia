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
if [[ $suite == heritage || $suite == tsx ]]; then
  cp "$tests/$suite.data" "$temp/data"
elif [[ $suite == nested ]]; then
  cat "$tests/nested.data" >"$temp/data"
  sed -n 's/^moved|/ok|/p' "$tests/methods.data" >>"$temp/data"
else
  grep -v '^moved|' "$tests/methods.data" >"$temp/data"
fi
while IFS='|' read -r policy path code; do
  if [[ $path == */* ]]; then mkdir -p "$(dirname "$path")"; fi
  if [[ $suite == nested && $path == statements.ts ]]; then
    grep -Fxq "nested_statements|$path|$code" "$tests/branches.data"
    continue
  fi
  if [[ $suite == heritage && $path == constraint.ts ]]; then
    grep -Fxq "heritage_constraint|$path|$code" "$tests/constraints.data"
    continue
  fi
  if [[ $policy == parameters ]]; then
    # dag.parameters compares the promoted case with its original Node IDs.
    case $suite in
      methods) key=arrow ;;
      nested|tsx) key=$suite ;;
      *) exit 1 ;;
    esac
    grep -Fxq "$key|$path|$code" "$tests/parameters.data"
    continue
  fi
  if [[ $policy == attributes ]]; then
    # dag.attributes compares this case with its original Node Anchor.
    grep -Fxq "attr|$path|$code" "$tests/attributes.data"
    continue
  fi
  if [[ $policy == imports ]]; then
    # dag.imports now checks this exact input against its original Anchor.
    grep -Fxq "tsx|$path|$code" "$tests/imports.data"
    continue
  fi
  if [[ $policy == heritage ]]; then
    printf '%b' "$code" >"$path"
    PATH=/nonexistent "$1" --files "$path" >"$temp/current"
    ids=$(awk '/^anchor /{printf " %s", $4}' "$temp/current")
    grep -Fxq "$suite $path$ids" "$tests/heritage.golden"
    echo "matched previous $path"
    rm "$path"
    continue
  fi
  printf '%b' "$code" >"$path"
  if [[ $policy == ok ]]; then
    paths=("$path" "${paths[@]}")
    PATH=/nonexistent "$2" "$path" <"$path" >>"$temp/shapes"
  else
    status=0
    PATH=/nonexistent "$1" --tree >"$temp/out" 2>"$temp/err" || status=$?
    [[ $status == 1 && ! -s "$temp/out" && $(cat "$temp/err") == 'source rejected' ]]
    if [[ $suite == heritage || $suite == tsx ]]; then
      for mode in --bases --resolve-method; do
        args=("$mode")
        if [[ $mode == --resolve-method ]]; then args+=(Leaf same); fi
        status=0
        PATH=/nonexistent "$1" "${args[@]}" >"$temp/out" 2>"$temp/err" || status=$?
        [[ $status == 1 && ! -s "$temp/out" && $(cat "$temp/err") == 'source rejected' ]]
      done
    fi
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
PATH=/nonexistent "$1" --files "${paths[@]}" "${paths[0]}" >"$temp/out"
diff -u "$temp/expected" "$temp/out"
echo "matched $(wc -l <"$temp/shapes") normalized shapes, tree and reversed selection"
if [[ $suite == heritage ]]; then
  sed -n '/^\[bases\]$/,/^\[queries\]$/{ /^\[/!p; }' "$tests/heritage.golden" >"$temp/expected"
  PATH=/nonexistent "$1" --bases >"$temp/out"
  diff -u "$temp/expected" "$temp/out"
  sed -n '/^\[queries\]$/,/^\[accepted\]$/{ /^\[/!p; }' "$tests/heritage.golden" >"$temp/queries"
  test -s "$temp/queries"
  while read -r owner method ids; do
    PATH=/nonexistent "$1" --resolve-method "$owner" "$method" >"$temp/out"
    [[ $(paste -sd ' ' "$temp/out") == "$ids" ]]
    echo "resolved $owner $method"
  done <"$temp/queries"
fi
