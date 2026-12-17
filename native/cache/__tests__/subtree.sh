#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/subtree.golden"
[[ ${#data[@]} == 26 ]]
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
args=("${data[@]:2:8}")
base=src/map/__tests__/fixtures
settings=repo/spec/domains
/bin/mkdir -p cache "$settings"
printf %s "${data[0]}" >"$settings/tree.json"
printf %s "${data[1]}" >"$settings/inner.json"
for i in {20..25}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
for p in "${args[@]}" "$base/ignored.cpp"; do
  /bin/mkdir -p "repo/${p%/*}"
  printf '%s\n' "$before" >"repo/$p"
done
[[ ${#args[3]} == 512 ]]
printf '%s\n' "${before/echo/copy}" >"repo/${args[3]}"
match() {
  local diff
  diff=$(patch "${args[$1]}")
  if [[ $1 == 3 ]]; then diff=${diff//echo/copy}; fi
  call "$diff"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[11+$1]}"'}' ]]
}
for i in {0..3}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
for i in {4..7}; do reject "$(patch "${args[i]}")"; done
reject "$(patch "$base/ignored.cpp")"
first=$(patch "${args[0]}")
# A bad rule alongside valid ownership must not be ignored.
extra="$settings/extra.json"
prefix='{"name":"extra","description":"negative","presetRules":[],"templateRules":[],"membership":['
for bad in '.*' '(?:.+/)?' '(?:.*/)*' '(.*/)?' '(?:.*/)?$' '(?:.*/)?(?:.*/)?'; do
  printf '%s{"pathPattern":"(^|/)not-present/%s[^/]+$"}]}' "$prefix" "$bad" >"$extra"
  reject "$first"
done
rule='{"pathPattern":"(^|/)not-present/(?:.*/)?[^/]+$"}'
many=$rule
for i in {2..128}; do many+=,$rule; done
printf '%s%s]}' "$prefix" "$many" >"$extra"
match 1
printf '%s%s,%s]}' "$prefix" "$many" "$rule" >"$extra"
reject "$first"
/bin/unlink "$extra"
# The exact same 512-byte path extended by one byte is outside the bound.
p=${args[3]%.cpp}x.cpp
/bin/cp "repo/${args[3]}" "repo/$p"
args+=("$p")
reject "$first"
unset 'args[8]'
match 0
# An occurrence in the temporary checkout's parent is not repo membership.
/bin/mkdir -p "$base"
/bin/mv repo cache "$base/"
cd "$base"
reject "$first"
echo "4 Node responses, 512 bytes and 128 filters accepted, $count rejected"
