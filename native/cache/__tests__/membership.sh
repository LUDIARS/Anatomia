#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/membership.golden"
[[ ${#data[@]} == 56 ]]
tmp=$(/usr/bin/mktemp -d)
trap '/bin/rm -rf -- "$tmp"' EXIT
cd "$tmp"
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
failure='{"jsonrpc":"2.0","id":2,"result":{"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]}}'
request() {
  local reply
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture verify-config "${args[@]}")
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) ]]
}
before='int echo(int x){return x;}'
after='int echo(int x){return 7;}'
patch() {
  local p=$1
  printf '%s' "diff --git a/$p b/$p\n--- a/$p\n+++ b/$p\n@@ -1 +1 @@\n-${2-$before}\n+${3-$after}\n"
}
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
paths=(src/cache/work.cpp src/providers/work.cpp engine/work.cpp engine/free.cpp)
dirs=(plugins spec/domains spec/data/ontology .anatomia/domains)
/bin/mkdir -p cache repo/{src/cache,src/providers,engine}
for p in "${paths[@]}" src/cache/ignored.cpp; do printf '%s\n' "$before" >"repo/$p"; done
for i in {0..3}; do
  dir=repo/${dirs[i]}
  /bin/mkdir -p "$dir"
  printf %s "${data[i]}" >"$dir/choice.json"
  printf %s "${data[55]}" >"$dir/common.json"
done
for i in {44..54}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
count=0
first=$(patch "${paths[0]}")
reject() {
  call "${1-$first}"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
check() {
  local i
  for i in 0 1 2; do
    call "$(patch "${paths[i]}")"
    [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[5+8*$1+i]}"'}' ]]
  done
  reject "$(patch engine/free.cpp)"
  reject "$(patch src/cache/ignored.cpp)"
  reject "$(patch engine/absent.cpp)"
  reject "$after"
}
args=(--plugin-dir plugins "${paths[@]}")
export ANATOMIA_PLUGIN_DIR="$tmp/repo/.anatomia/domains"
check 0
args=("${paths[@]}")
export ANATOMIA_PLUGIN_DIR="$tmp/repo/plugins"
check 1
export ANATOMIA_PLUGIN_DIR="$tmp"
reject
export ANATOMIA_PLUGIN_DIR="$tmp/repo/missing"
reject
unset ANATOMIA_PLUGIN_DIR
args=(--plugin-dir absent "${paths[@]}"); reject
args=(--plugin-dir ../plugins "${paths[@]}"); reject
args=(); reject
args=("${paths[@]}" engine/work.cpp); reject
args=("${paths[@]}" absent.cpp); reject
args=("${paths[@]}")
check 2
reject "$(patch src/cache/work.cpp "$before" "$before")"
reject "$(patch src/cache/work.cpp "$after" "$before")"
reject "$first$first"
reject "${first/cache/providers}"
# No recovery by merging in a lower-priority configuration.
dir=repo/spec/domains
/bin/mv "$dir" saved
/bin/mkdir "$dir"
reject
/bin/rmdir "$dir"
/bin/ln -s ../data/ontology "$dir"
reject
/bin/unlink "$dir"
/bin/mv saved "$dir"
/bin/cp "$dir/choice.json" "$dir/duplicate.json"
reject
/bin/unlink "$dir/duplicate.json"
record=${data[1]}
for bad in '{}' "${record/current/unassigned}" "${record/echo/.\*}" "${record/echo/other}" "${record/\[\]/[1]}"; do
  printf %s "$bad" >"$dir/choice.json"
  reject
done
printf %s "$record" >"$dir/choice.json"
/bin/mv "$dir/choice.json" held
/bin/ln -s ../../../held "$dir/choice.json"
reject
/bin/mv "$dir" disabled
check 3
/bin/mv repo/spec/data/ontology disabled2
check 4
/bin/mv repo/.anatomia/domains disabled3
reject
echo "5 configuration sources, 15 exact Node results, $count rejected"
