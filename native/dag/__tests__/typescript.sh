#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin
tests=$(dirname "$0")
exe=$1
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
mkdir "$temp/root"
cd "$temp/root"
accept() {
  awk -v key="[$1]" '/^\[/{copy=($0==key);next}copy' "$tests/typescript.golden" >"$temp/expected"
  test -s "$temp/expected"
  shift
  PATH=/nonexistent "$exe" "$@" >"$temp/actual"
  diff -u "$temp/expected" "$temp/actual"
}
reject() {
  local status=0
  PATH=/nonexistent "$exe" --tree >"$temp/actual" 2>"$temp/error" || status=$?
  [[ $status == 1 && ! -s "$temp/actual" ]]
  grep -Exq 'source rejected|unsupported language' "$temp/error"
  if grep -Eq 'Sanitizer|runtime error' "$temp/error"; then cat "$temp/error"; exit 1; fi
  echo "rejected $1"
  rm "$1"
}
prior=""
while IFS='|' read -r key path code; do
  if [[ -n $prior && $prior != "$key" && $prior != reject ]]; then
    accept "$prior" --tree
    echo "matched $prior"
    if [[ $prior == base ]]; then
      accept base --files lib/c.ts 'lib\b.TS' empty.ts ./a.ts a.ts
      echo 'matched explicit'
    fi
  fi
  prior=$key
  mkdir -p "$(dirname "$path")"
  printf '%b' "$code" >"$path"
  if [[ $key == reject ]]; then
    case "$path" in
      arrow.ts|class.ts|mixed.ts|nested.ts|call.ts|generic.ts|string.ts)
        # The old reject section retains Node IDs even for formerly unsupported syntax.
        PATH=/nonexistent "$exe" --files "$path" >"$temp/now"
        ids=$(awk '/^anchor /{printf "%s%c%s%c", sep, 34, $4, 34; sep=","}' "$temp/now")
        printf -v legacy '["%s",false,[%s]]' "$path" "$ids"
        grep -Fxq "$legacy" "$tests/typescript.golden"
        echo "matched promoted $path"
        rm "$path"
        ;;
      *) reject "$path" ;;
    esac
  fi
done <"$tests/typescript.data"
for path in mixed.cpp mixed.js mixed.tsx mixed.cs mixed.mts; do
  printf '@' >"$path"
  reject "$path"
done
printf '\377' >bad.ts
reject bad.ts
printf 'function f(){}\0' >nul.ts
reject nul.ts
printf 'function f(){return ' >depth.ts
printf '%.0s(' {1..150} >>depth.ts
printf '1' >>depth.ts
printf '%.0s)' {1..150} >>depth.ts
printf ';}' >>depth.ts
reject depth.ts
# Verify the same aggregate via the trusted Git fixture adapter, without
# introducing any Git dependency into the standalone TypeScript parser.
env -i /usr/bin/git init -q
printf 'ignored.ts\n' >.gitignore
printf '@' >ignored.ts
PATH=/nonexistent /bin/bash "$tests/../../git-tree.sh" "$exe" >"$temp/actual"
diff -u "$temp/expected" "$temp/actual"
echo 'matched git policy'
