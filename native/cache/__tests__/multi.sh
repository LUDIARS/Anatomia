#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/multi.golden"
[[ ${#data[@]} == 39 ]]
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
args=(src/cache/c.cpp src/cache/a.cpp src/cache/b.cpp)
/bin/mkdir -p repo/spec/domains repo/src/cache cache
printf %s "${data[0]}" > repo/spec/domains/cache.json
printf '%s\n' "${data[1]}" > repo/src/cache/a.cpp
printf '%s\n' "${data[@]:2:3}" > repo/src/cache/b.cpp
printf '%s\n' "${data[@]:5:2}" > repo/src/cache/c.cpp
for i in {34..38}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
match() {
  call "${data[7+$1]:1:-1}"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[15+$1]}"'}' ]]
}
for i in {0..7}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
for i in {23..33}; do reject "${data[i]:1:-1}"; done
all=${data[13]:1:-1}
# Both earlier sections remain valid when only the last one fails.
printf '%s\n' "${data[5]}" "${data[6]/cider/other}" >repo/src/cache/c.cpp
reject "$all"
printf '%s\n' "${data[5]}" "${data[6]}" >repo/src/cache/c.cpp
args+=(src/cache/c.cpp)
reject "$all"
unset 'args[3]'
/bin/mkdir repo/other
/bin/cp repo/src/cache/c.cpp repo/other/c.cpp
args+=(other/c.cpp)
reject "${all//src\/cache\/c.cpp/other\/c.cpp}"
unset 'args[3]'
# Drop only the changed-code embedding for c. a+b is still a full hit.
key=cache/27f9295ab584bd93823340d65cb3e770b8c32ece624257d17f94d25a4b21784d.json
/bin/mv "$key" held
match 0
reject "$all"
reject "${data[14]:1:-1}"
/bin/mv held "$key"
match 6
echo "8 multi-file responses, $count rejections and restored response"
