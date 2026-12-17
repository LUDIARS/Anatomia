#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/verify.golden"
[[ ${#data[@]} == 7 ]]
tmp=$(/usr/bin/mktemp -d)
trap '/bin/rm -rf -- "$tmp"' EXIT
cd "$tmp"
init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}'
ready='{"jsonrpc":"2.0","method":"notifications/initialized"}'
call='{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"int echo(int x){return x;}"}}}'
copy=${call/echo/copy}
literal=${copy/return x/return 7}
failure='{"jsonrpc":"2.0","id":2,"result":{"isError":true,"content":[{"type":"text","text":"Cached verification unavailable"}]}}'
request() {
  local reply
  reply=$(printf '%s\n' "$init" "$ready" "$@" | "$exe" --fixture verify)
  mapfile -t rows <<<"$reply"
  [[ ${#rows[@]} == $(($#+1)) ]]
}
request "$call"
[[ ${rows[1]} == "$failure" ]]
for i in 0 1 2 3; do
  files[i]=${data[i]%% *}
  [[ ${files[i]} =~ ^[a-f0-9]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"${files[i]}"
done
request "$call" "$copy" "$literal" "$call"
for i in 0 1 2; do
  [[ ${rows[i+1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[i+4]}"'}' ]]
done
[[ ${rows[1]} == "${rows[4]}" ]]
for i in 0 1 2 3; do
  diff=$call
  if ((i==0)); then diff=$copy; fi
  file=${files[i]}
  /bin/mv "$file" previous
  request "$diff"
  [[ ${rows[1]} == "$failure" && ! -e $file ]]
  printf %s '{"vector":[]}' >"$file"
  request "$diff"
  [[ ${rows[1]} == "$failure" ]]
  /bin/mv previous "$file"
done
record=${data[3]#* }
printf %s "${record/probe/other}" >"${files[3]}"
request "$call"
[[ ${rows[1]} == "$failure" ]]
printf %s "${data[3]#* }" >"${files[3]}"
request "${call/echo/missing}" "${call/return x/return x+x}" "${call/return x;/return (x;}" "${call/\"diff\"/\"project\":\"other\",\"diff\"}" "$call"
for i in 1 2 3 4; do [[ ${rows[i]} == "$failure" ]]; done
[[ ${rows[5]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[4]}"'}' ]]
echo 'verify: 3 Node verdicts matched, repeat and recovery matched, 14 unavailable cases rejected'
