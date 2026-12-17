#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/cosine.golden"
[[ ${#data[@]} == 22 ]]
tmp=$(/usr/bin/mktemp -d)
trap '/bin/rm -rf -- "$tmp"' EXIT
cd "$tmp"
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
failure='{"jsonrpc":"2.0","id":2,"result":{"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]}}'
request() {
  local reply
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture verify-many)
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) ]]
}
call='{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"int echo(int x){return x;}"}}}'
for ((i=12;i>=0;--i)); do
  file[i]=${data[i]%% *}
  [[ ${file[i]} =~ ^[0-9a-f]{64}\.json$ ]]
  bytes[i]=${data[i]#* }
  printf %s "${bytes[i]}" >"${file[i]}"
done
check_all() {
  local i name
  local -a calls
  for ((i=13;i<22;i++)); do
    name=${data[i]%% *}
    calls+=("${call/echo/$name}")
  done
  request "${calls[@]}"
  for ((i=13;i<22;i++)); do
    [[ ${rows[i-12]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[i]#* }"'}' ]]
  done
}
check_all
# Reordered fields are equivalent. Rules retain their original order.
key=${file[1]%.json}
printf '{"cacheKey":"%s", "complexity":"medium","specRefs":[],"keyAnchors":["078c69fc303574ed"],"rules":[],"summary":"another","domain":"adapter"}' "$key" >"${file[1]}"
check_all
printf %s "${bytes[1]}" >"${file[1]}"
count=0
reject() {
  printf %s "$2" >"${file[$1]}"
  request "${call/echo/exact}"
  [[ ${rows[1]} == "$failure" ]]
  printf %s "${bytes[$1]}" >"${file[$1]}"
  ((++count))
}
for v in '' '0,1' '0,0,0,0,0' '"1"' null NaN Infinity '1e999' '1e200' '01' '1.' '+1' '1e' '[]' 'true' '1,'; do
  reject 6 '{"vector":['"$v"',0,0,0]}'
done
reject 6 '{"vector":[]}'
reject 6 '{"vector":[1,0,0,0],"vector":[1,0,0,0]}'
reject 6 '{"vector":[1,0,0,0]}{}'
reject 6 '{"vector":['"$(printf '0,%.0s' {1..4096})"'0]}'
reject 9 '{"vector":[1,0]}'
reject 8 '{"vector":[null,1,2,3]}'
record=${bytes[1]}
reject 1 "${record/adapter/other}"
reject 1 "${record/medium/unknown}"
reject 1 "${record/$key/invalid}"
reject 1 "${record/\[\]/[1]}"
reject 1 "${record/another/}"
reject 1 "${record/another/$'\xff'}"
reject 1 "${record/another/changed}"
reject 1 "${record/\{/\{\"summary\":\"duplicate\",}"
reject 10 "${bytes[10]/second/changed}"
check_all
echo "9 matching Node results, reordered fields, $count invalid cases rejected and recovery matched"
