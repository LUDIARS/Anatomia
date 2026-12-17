#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t defs < "${0%/*}/domains.golden"
mapfile -t data < "${0%/*}/all.golden"
[[ ${#data[@]} == 48 ]]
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
settings=repo/spec/domains
/bin/mkdir -p "$settings" cache
for i in {0..9}; do printf %s "${defs[i]}" >"$settings/$i.json"; done
args=("${data[@]:0:13}")
for p in "${args[@]}"; do
  /bin/mkdir -p "repo/${p%/*}"
  printf '%s\n' "$before" >"repo/$p"
done
for i in {27..47}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
for i in {0..12}; do
  call "$(patch "${args[i]}")"
  if ((i<11)); then
    [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[14+i]}"'}' ]]
  else
    [[ ${rows[1]} == "$failure" ]]
  fi
done
# A malformed alternative in the real definition must invalidate the full set.
[[ ${defs[9]} == *'"supply-verify"'* ]]
printf %s "${defs[9]/measure|self-analyze/measure|}" >"$settings/9.json"
call "$(patch "${args[0]}")"
[[ ${rows[1]} == "$failure" ]]
echo '10 domains, 11 matched, 2 excluded, invalid alternative refused'
