#!/bin/bash
set -euo pipefail
export PATH=/nonexistent
exe=$1
mapfile -t data < "${0%/*}/mixed.golden"
mapfile -t invalid < "${0%/*}/mixed.invalid"
[[ ${#data[@]} == 43 ]]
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
args=(src/cache/work.cpp)
/bin/mkdir -p repo/spec/domains repo/src/cache cache
printf %s "${data[0]}" > repo/spec/domains/cache.json
printf '%s\n' "${data[@]:1:18}" > repo/src/cache/work.cpp
for i in {35..42}; do
  name=${data[i]%% *}
  [[ $name =~ ^[0-9a-f]{64}\.json$ ]]
  printf %s "${data[i]#* }" >"cache/$name"
done
call() {
  request '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"anatomia.verify","arguments":{"diff":"'"$1"'"}}}'
}
match() {
  call "${data[19+$1]:1:-1}"
  [[ ${rows[1]} == '{"jsonrpc":"2.0","id":2,"result":'"${data[27+$1]}"'}' ]]
}
for i in {0..7}; do match "$i"; done
count=0
reject() {
  call "$1"
  [[ ${rows[1]} == "$failure" ]]
  ((++count))
}
[[ ${#invalid[@]} == 14 ]]
for d in "${invalid[@]}"; do reject "${d:1:-1}"; done
a=${data[19]:1:-1}
b=${data[24]:1:-1}
reject "${a//work.cpp/outside.cpp}"
reject "$a${a//work.cpp/other.cpp}"
reject "${b/+6,3/+7,3}"
reject "${b/-5,4/-2,4}"
reject "${b:0:-4}"
reject "${a/return x + 2/return x + 2 + 1}"
reject "${a/return x + 2/return (x)}"
reject "${a/return x + 2/return x + y}"
/bin/mv cache saved
/bin/mkdir cache
reject "$a"
/bin/rmdir cache
/bin/mv saved cache
# The last hunk has a stale preimage. No result from the first may escape.
/bin/sed -i 's/int alpha/int other/' repo/src/cache/work.cpp
reject "$b"
printf '%s\n' "${data[@]:1:18}" > repo/src/cache/work.cpp
match 5
echo "8 complete mixed responses, $count rejections and restored response"
